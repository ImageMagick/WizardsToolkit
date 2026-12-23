/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%    PPPP    AAA   SSSSS  SSSSS  PPPP   H   H  RRRR    AAA   SSSSS  EEEEE     %
%    P   P  A   A  SS     SS     P   P  H   H  R   R  A   A  SS     E         %
%    PPPP   AAAAA   SSS    SSS   PPPP   HHHHH  RRRR   AAAAA   SSS   EEE       %
%    P      A   A     SS     SS  P      H   H  R R    A   A     SS  E         %
%    P      A   A  SSSSS  SSSSS  P      H   H  R  R   A   A  SSSSS  EEEEE     %
%                                                                             %
%                                                                             %
%                     Wizard's Toolkit Passphrase Methods                     %
%                                                                             %
%                             Software Design                                 %
%                                 Cristy                                      %
%                               March 2003                                    %
%                                                                             %
%                                                                             %
%  Copyright @ 1999 ImageMagick Studio LLC, a non-profit organization         %
%  dedicated to making software imaging solutions freely available.           %
%                                                                             %
%  You may not use this file except in compliance with the License.  You may  %
%  obtain a copy of the License at                                            %
%                                                                             %
%    https://imagemagick.org/script/license.php                               %
%                                                                             %
%  Unless required by applicable law or agreed to in writing, software        %
%  distributed under the License is distributed on an "AS IS" BASIS,          %
%  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.   %
%  See the License for the specific language governing permissions and        %
%  limitations under the License.                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%
*/

#include "wizard/studio.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/memory_.h"
#include "wizard/passphrase.h"
#include "wizard/sha2256.h"
#include "wizard/utility-private.h"
#if defined(WIZARDSTOOLKIT_HAVE_TERMIOS_H)
#include <termios.h>
#endif

/*
  Define declarations.
*/
#ifdef TCSASOFT
# define _T_FLUSH  (TCSAFLUSH | TCSASOFT)
#else
# define _T_FLUSH  (TCSAFLUSH)
#endif

#if !defined(_POSIX_VDISABLE) && defined(VDISABLE)
# define _POSIX_VDISABLE  VDISABLE
#endif

#define _PATH_TTY "/dev/tty"

#if !defined(O_NOCTTY)
# define O_NOCTTY  0
#endif

/*
  Typedef declarations.
*/
typedef enum
{
  EchoOffMode    = 0x00,  /* Turn off echo (default). */
  EchoOnMode     = 0x01,  /* Leave echo on. */
  RequireTTYMode = 0x02,  /* Fail if there is no tty. */
  ForceLowerMode = 0x04,  /* Force input to lower case. */
  ForceUpperMode = 0x08,  /* Force input to upper case. */
  SevenBitMode   = 0x10,  /* Strip the high bit from input. */
  StdinMode      = 0x20   /* Read from stdin, not /dev/tty */
} PassphraseMode;

/*
  Global declarations.
*/
static volatile sig_atomic_t
  signal_number = 0;

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P h r a s e                                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPhrase() gets a phrase from the terminal.
%
%  The format of the GetPhrase method is:
%
%      WizardBooleanType GetPhrase(const char *prompt,PassphraseMode flags,
%        StringInfo *phrase)
%
%  A description of each parameter follows:
%
%    o prompt: Prompt the user for the passphrase.
%
%    o flags: modify the behavior of this method by setting one or more of
%      these flags:
%
%        EchoOffMode     Turn off echo (default).
%        EchoOnMode      Leave echo on.
%        RequireTTYMode  Fail if there is no tty.
%        ForceLowerMode  Force input to lower case.
%        ForceUpperMode  Force input to upper case.
%        SevenBitMode    Strip the high bit from input.
%        StdinMode       Read from stdin, not /dev/tty.
%
%    o phrase: The passphrase is returned in this buffer.  The method returns
%      WizardFalse (with errno set) on read errors, end of file before any
%      input, or input longer than the buffer (it is never truncated silently).
%
*/

static void SignalHandler(int signal)
{
  signal_number=(sig_atomic_t) signal;
}

static void WipeBuffer(unsigned char *buffer,const size_t length)
{
  volatile unsigned char
    *p;

  size_t
    i;

  /*
    Zero memory in a way the optimizer is not allowed to elide.
  */
  p=(volatile unsigned char *) buffer;
  for (i=0; i < length; i++)
    p[i]=0;
}

static WizardBooleanType GetPhrase(const char *prompt,PassphraseMode flags,
  StringInfo *phrase)
{
  ssize_t
    count;

#if defined(WIZARDSTOOLKIT_HAVE_TERMIOS_H)
  int
    error,
    input,
    output;

  size_t
    length,
    limit;

  struct sigaction
    action,
    sigalrm,
    sighup,
    sigint,
    sigpipe,
    sigquit,
    sigterm,
    sigtstp,
    sigttin,
    sigttou;

  struct termios
    attributes,
    save_attributes;

  unsigned char
    c,
    *datum,
    *p;

  WizardBooleanType
    echo_off,
    overflow,
    restore,
    status;

  /*
    Read and write to _PATH_TTY if available, otherwise from stdin.
  */
  signal_number=0;
  input=STDIN_FILENO;
  output=STDERR_FILENO;
  if ((flags & StdinMode) != 0)
    {
      if ((flags & RequireTTYMode) != 0)
        {
          errno=ENOTTY;
          return(WizardFalse);
        }
    }
  else
    {
      input=open_utf8(_PATH_TTY,O_RDWR | O_NOCTTY,0);
      if (input == -1)
        return(WizardFalse);
      output=input;
    }
  /*
    Set our signal handler.
  */
  (void) sigemptyset(&action.sa_mask);
  action.sa_flags=0;  /* don't restart system calls */
  action.sa_handler=SignalHandler;
  (void) sigaction(SIGALRM,&action,&sigalrm);
  (void) sigaction(SIGHUP,&action,&sighup);
  (void) sigaction(SIGINT,&action,&sigint);
  (void) sigaction(SIGPIPE,&action,&sigpipe);
  (void) sigaction(SIGQUIT,&action,&sigquit);
  (void) sigaction(SIGTERM,&action,&sigterm);
  (void) sigaction(SIGTSTP,&action,&sigtstp);
  (void) sigaction(SIGTTIN,&action,&sigttin);
  (void) sigaction(SIGTTOU,&action,&sigttou);
  restore=WizardFalse;
  echo_off=WizardFalse;
  if ((input == STDIN_FILENO) || (tcgetattr(input,&save_attributes) != 0))
    (void) memset(&save_attributes,0,sizeof(save_attributes));
  else
    {
      /*
        Turn off echo.
      */
      attributes=save_attributes;
      if ((flags & EchoOnMode) == 0)
        attributes.c_lflag&=(~(ECHO | ECHONL));
#if defined(VSTATUS)
      if (attributes.c_cc[VSTATUS] != _POSIX_VDISABLE)
        attributes.c_cc[VSTATUS]=_POSIX_VDISABLE;
#endif
      if (tcsetattr(input,_T_FLUSH,&attributes) == 0)
        {
          restore=WizardTrue;
          echo_off=(flags & EchoOnMode) == 0 ? WizardTrue : WizardFalse;
        }
    }
  if ((flags & StdinMode) == 0)
    {
      count=write(output,prompt,strlen(prompt));
      (void) count;
    }
  SetStringInfoLength(phrase,WizardPathExtent);
  datum=GetStringInfoDatum(phrase);
  limit=GetStringInfoLength(phrase)-1;
  p=datum;
  overflow=WizardFalse;
  while (((count=read(input,&c,1)) == 1) && (c != '\n') && (c != '\r'))
  {
    if ((size_t) (p-datum) >= limit)
      {
        /*
          Keep draining the line so the terminal is left in a sane state, but
          never silently truncate a passphrase.
        */
        overflow=WizardTrue;
        continue;
      }
    if ((flags & SevenBitMode) != 0)
      c&=0x7f;
    if (isalpha((int) c) != 0)
      {
        if ((flags & ForceLowerMode) != 0)
          c=(unsigned char) tolower((int) c);
        if ((flags & ForceUpperMode) != 0)
          c=(unsigned char) toupper((int) c);
      }
    *p++=c;
  }
  error=errno;
  *p='\0';
  length=(size_t) (p-datum);
  status=WizardTrue;
  if (count < 0)
    status=WizardFalse;
  else
    if (overflow != WizardFalse)
      {
        status=WizardFalse;
        error=ENOBUFS;
      }
    else
      if ((count == 0) && (length == 0))
        {
          /*
            End of file with nothing entered.
          */
          status=WizardFalse;
          error=EIO;
        }
  if (status == WizardFalse)
    {
      WipeBuffer(datum,length);
      length=0;
    }
  SetStringInfoLength(phrase,length);
  if (echo_off != WizardFalse)
    {
      count=write(output,"\n",1);
      (void) count;
    }
  /*
    Restore old terminal settings and signals.
  */
  if (restore != WizardFalse)
    (void) tcsetattr(input,_T_FLUSH,&save_attributes);
  (void) sigaction(SIGALRM,&sigalrm,(struct sigaction *) NULL);
  (void) sigaction(SIGHUP,&sighup,(struct sigaction *) NULL);
  (void) sigaction(SIGINT,&sigint,(struct sigaction *) NULL);
  (void) sigaction(SIGQUIT,&sigquit,(struct sigaction *) NULL);
  (void) sigaction(SIGPIPE,&sigpipe,(struct sigaction *) NULL);
  (void) sigaction(SIGTERM,&sigterm,(struct sigaction *) NULL);
  (void) sigaction(SIGTSTP,&sigtstp,(struct sigaction *) NULL);
  (void) sigaction(SIGTTIN,&sigttin,(struct sigaction *) NULL);
  (void) sigaction(SIGTTOU,&sigttou,(struct sigaction *) NULL);
  if (input != STDIN_FILENO)
    (void) close(input);
  if (signal_number != 0)
    {
      /*
        We were interrupted by a signal.
      */
      (void) kill((pid_t) getpid(),(int) signal_number);
      if ((signal_number == (sig_atomic_t) SIGTSTP) ||
          (signal_number == (sig_atomic_t) SIGTTIN) ||
          (signal_number == (sig_atomic_t) SIGTTOU))
        return(GetPhrase(prompt,flags,phrase));
    }
  errno=error;
  return(status);
#else
  {
    unsigned char
      *datum;

    /*
      No termios: no echo control and no phrase flags; read one line.
    */
    (void) flags;
    (void) fputs(prompt,stdout);
    (void) fflush(stdout);
    SetStringInfoLength(phrase,WizardPathExtent);
    datum=GetStringInfoDatum(phrase);
    count=read(fileno(stdin),datum,WizardPathExtent-1);
    if (count < 0)
      return(WizardFalse);
    while ((count > 0) && ((datum[count-1] == '\n') || (datum[count-1] == '\r')))
      count--;
    datum[count]='\0';
    SetStringInfoLength(phrase,(size_t) count);
    return(WizardTrue);
  }
#endif
}


/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e r i v e P a s s p h r a s e K e y                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DerivePassphraseKey() derives a key from a passphrase with PBKDF2 (RFC 8018)
%  using HMAC-SHA256 as the pseudorandom function.  The iteration count makes
%  each passphrase guess expensive for anyone holding a wrapped key.
%
%  The format of the DerivePassphraseKey method is:
%
%      StringInfo *DerivePassphraseKey(const StringInfo *passphrase,
%        const StringInfo *salt,const size_t iterations,const size_t length)
%
%  A description of each parameter follows:
%
%    o passphrase: The passphrase.
%
%    o salt: The salt; use a fresh random value for every derived key.
%
%    o iterations: The PBKDF2 iteration count.
%
%    o length: The derived key length in bytes.
%
*/

static void HashPassphraseBlock(const SHA2256Info *inner_info,
  const SHA2256Info *outer_info,SHA2256Info *hash_info,StringInfo *message)
{
  /*
    message = HMAC(passphrase,message), where the inner and outer hashes have
    already accumulated the padded passphrase.
  */
  CopySHA2256State(inner_info,hash_info);
  (void) UpdateSHA2256(hash_info,message);
  (void) FinalizeSHA2256(hash_info);
  SetStringInfoLength(message,GetSHA2256Digestsize(hash_info));
  SetStringInfo(message,GetSHA2256Digest(hash_info));
  CopySHA2256State(outer_info,hash_info);
  (void) UpdateSHA2256(hash_info,message);
  (void) FinalizeSHA2256(hash_info);
  SetStringInfo(message,GetSHA2256Digest(hash_info));
}

WizardExport StringInfo *DerivePassphraseKey(const StringInfo *passphrase,
  const StringInfo *salt,const size_t iterations,const size_t length)
{
  SHA2256Info
    *hash_info,
    *inner_info,
    *outer_info;

  size_t
    block,
    digestsize,
    extent,
    i,
    j;

  StringInfo
    *key,
    *message,
    *pad;

  unsigned char
    *accumulator,
    *p;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,passphrase != (const StringInfo *) NULL);
  WizardAssert(AuthenticateDomain,salt != (const StringInfo *) NULL);
  WizardAssert(AuthenticateDomain,iterations != 0);
  hash_info=AcquireSHA2256Info();
  inner_info=AcquireSHA2256Info();
  outer_info=AcquireSHA2256Info();
  digestsize=GetSHA2256Digestsize(hash_info);
  /*
    Accumulate the padded passphrase once: every HMAC below starts from these
    two states, which halves the work of each iteration.
  */
  pad=AcquireStringInfo(GetSHA2256Blocksize(hash_info));
  if (GetStringInfoLength(passphrase) <= GetStringInfoLength(pad))
    SetStringInfo(pad,passphrase);
  else
    {
      (void) UpdateSHA2256(hash_info,passphrase);
      (void) FinalizeSHA2256(hash_info);
      SetStringInfo(pad,GetSHA2256Digest(hash_info));
    }
  p=GetStringInfoDatum(pad);
  for (i=0; i < GetStringInfoLength(pad); i++)
    p[i]^=0x36;
  (void) UpdateSHA2256(inner_info,pad);
  for (i=0; i < GetStringInfoLength(pad); i++)
    p[i]^=0x36 ^ 0x5c;
  (void) UpdateSHA2256(outer_info,pad);
  ResetStringInfo(pad);
  pad=DestroyStringInfo(pad);
  key=AcquireStringInfo(length);
  message=AcquireStringInfo(GetStringInfoLength(salt)+4);
  accumulator=(unsigned char *) AcquireQuantumMemory(digestsize,
    sizeof(*accumulator));
  if (accumulator == (unsigned char *) NULL)
    ThrowWizardFatalError(AuthenticateDomain,MemoryError);
  for (block=1, extent=0; extent < length; block++)
  {
    /*
      T(block) = U(1) ^ U(2) ^ ... ^ U(iterations), where
      U(1) = HMAC(passphrase, salt || block) and U(i) = HMAC(passphrase,U(i-1)).
    */
    SetStringInfoLength(message,GetStringInfoLength(salt)+4);
    p=GetStringInfoDatum(message);
    (void) memcpy(p,GetStringInfoDatum(salt),GetStringInfoLength(salt));
    p+=GetStringInfoLength(salt);
    p[0]=(unsigned char) (block >> 24);
    p[1]=(unsigned char) (block >> 16);
    p[2]=(unsigned char) (block >> 8);
    p[3]=(unsigned char) block;
    HashPassphraseBlock(inner_info,outer_info,hash_info,message);
    (void) memcpy(accumulator,GetStringInfoDatum(message),digestsize);
    for (i=1; i < iterations; i++)
    {
      HashPassphraseBlock(inner_info,outer_info,hash_info,message);
      p=GetStringInfoDatum(message);
      for (j=0; j < digestsize; j++)
        accumulator[j]^=p[j];
    }
    for (j=0; (j < digestsize) && (extent < length); j++)
      GetStringInfoDatum(key)[extent++]=accumulator[j];
  }
  (void) ResetWizardMemory(accumulator,0,digestsize);
  accumulator=(unsigned char *) RelinquishWizardMemory(accumulator);
  ResetStringInfo(message);
  message=DestroyStringInfo(message);
  outer_info=DestroySHA2256Info(outer_info);
  inner_info=DestroySHA2256Info(inner_info);
  hash_info=DestroySHA2256Info(hash_info);
  return(key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P a s s p h r a s e                                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPassphrase() prompts for a passphrase twice, without echo, until both
%  entries match, and returns it.  It returns NULL (and throws an exception) if
%  the passphrase could not be read, was too long, or end of file was reached.
%  The caller owns the returned StringInfo.
%
%  The format of the GetPassphrase method is:
%
%      StringInfo GetPassphrase(ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o exception: return any errors or warnings in this structure.
%
*/
static StringInfo *DestroyPhrase(StringInfo *phrase)
{
  /*
    Wipe a passphrase buffer before releasing it.
  */
  WipeBuffer(GetStringInfoDatum(phrase),GetStringInfoLength(phrase));
  return(DestroyStringInfo(phrase));
}

WizardExport StringInfo *GetPassphrase(ExceptionInfo *exception)
{
  char
    prompt[WizardPathExtent];

  int
    error;

  ssize_t
    count;

  StringInfo
    *phrase,
    *rephrase;

  WizardBooleanType
    status;

  phrase=AcquireStringInfo(WizardPathExtent);
  rephrase=AcquireStringInfo(WizardPathExtent);
  (void) FormatLocaleString(prompt,WizardPathExtent,
    "Enter the passphrase (maximum of %d characters)\n",WizardPathExtent-1);
  count=write(STDERR_FILENO,prompt,strlen(prompt));
  (void) count;
  for ( ; ; )
  {
    status=GetPhrase("Enter passphrase: ",EchoOffMode,phrase);
    if (status != WizardFalse)
      status=GetPhrase("Enter same passphrase again: ",EchoOffMode,rephrase);
    if (status == WizardFalse)
      {
        error=errno;
        phrase=DestroyPhrase(phrase);
        rephrase=DestroyPhrase(rephrase);
        (void) ThrowWizardException(exception,GetWizardModule(),
          AuthenticateError,"unable to get pass phrase `%s'",strerror(error));
        return((StringInfo *) NULL);
      }
    if (CompareStringInfo(phrase,rephrase) == 0)
      break;
    (void) PrintWizardString(stderr,"Passphrases are different.  Try again.\n");
  }
  rephrase=DestroyPhrase(rephrase);
  return(phrase);
}
