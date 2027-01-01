/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%               K   K  EEEEE  Y   Y  RRRR   IIIII  N   N   GGGG               %
%               K  K   E       Y Y   R   R    I    NN  N  G                   %
%               KKK    EEE      Y    RRRR     I    N N N  G GGG               %
%               K  K   E        Y    R R      I    N  NN  G   G               %
%               K   K  EEEEE    Y    R  R   IIIII  N   N   GGGG               %
%                                                                             %
%                                                                             %
%          Import, Export, or List Properties of Keys in the Keyring          %
%                                                                             %
%                              Software Design                                %
%                                  Cristy                                     %
%                                January 2008                                 %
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

/*
  Include declarations.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "wizard/studio.h"
#include "wizard/WizardsToolkit.h"
#include "wizard/blob-private.h"
#include "wizard/exception-private.h"
#include "wizard/string-private.h"
#include "wizard/utility-private.h"
#if defined(WIZARDSTOOLKIT_HAVE_UTIME)
#if defined(WIZARDSTOOLKIT_HAVE_UTIME_H)
#include <utime.h>
#else
#include <sys/utime.h>
#endif
#endif
#if defined(WIZARDSTOOLKIT_WINDOWS_SUPPORT)
#include <windows.h>
#endif
#include "content.h"
#include "utility_.h"

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
+   K e y r i n g C o m m a n d                                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  KeyringCommand() imports, exports, or lists properties of keys in your
%  keyring.
%
%  The format of the KeyringCommand method is:
%
%      WizardBooleanType KeyringCommand(int argc,char **argv,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o argc: The number of elements in the argument vector.
%
%    o argv: A text array containing the command line arguments.
%
%    o exception: Return any errors or warnings in this structure.
%
*/

static void KeyringUsage()
{
  static const char
    *options[]=
    {
      "-debug events        display copious debugging information",
      "-export id           export a key from your keyring",
      "-generate            generate an ML-KEM-1024 public/private key pair",
      "-help                print program options",
      "-key hash            derive the private key wrapping key with this hash",
      "-keyring filename    add the private key to this keyring",
      "-list type           print a list of supported option arguments",
      "-log format          format of debugging information",
      "-passphrase filename get the passphrase from this file",
      "-version             print version information",
      (char *) NULL
    };

  const char
    **p;

  (void) fprintf(stdout,"Version: %s\n",GetWizardVersion(
    (size_t *) NULL));
  (void) fprintf(stdout,"Copyright: %s\n\n",GetWizardCopyright());
  (void) fprintf(stdout,"Usage: %s [options ...] [ keyring ...] keyring.rdf\n",
    GetClientName());
  (void) fprintf(stdout,"       %s [options ...] -export id [ keyring ...] "
    "keyring.xdm\n",GetClientName());
  (void) fprintf(stdout,"       %s [options ...] -generate public.key\n",
    GetClientName());
  (void) fprintf(stdout,"\nWhere options include:\n");
  for (p=options; *p != (char *) NULL; p++)
    (void) fprintf(stdout,"  %s\n",*p);
  exit(0);
}

WizardExport WizardBooleanType ExportKeyring(int argc,char **argv,
  ExceptionInfo *exception)
{
#define DestroyKeyring() \
{ \
  for (i=0; i < (ssize_t) argc; i++) \
    argv[i]=DestroyString(argv[i]); \
  argv=(char **) RelinquishWizardMemory(argv); \
}
#define ThrowKeyringException(asperity,tag,context) \
{ \
  (void) ThrowWizardException(exception,GetWizardModule(),asperity,tag, \
    context); \
  DestroyKeyring(); \
  return(WizardFalse); \
}
#define ThrowInvalidArgumentException(option,argument) \
{ \
  (void) ThrowWizardException(exception,GetWizardModule(),OptionError, \
    "invalid argument: `%s': %s",argument,option); \
  DestroyKeyring(); \
  return(WizardFalse); \
}

  const char
    *filename,
    *keyring,
    *option;

  KeyringInfo
    *keyring_info;

  size_t
    sources;

  ssize_t
    i;

  StringInfo
    *id;

  WizardBooleanType
    status;

  /*
    Parse command-line options.
  */
  status=WizardFalse;
  keyring=(const char *) NULL;
  id=(StringInfo *) NULL;
  sources=0;
  filename=argv[argc-1];
  for (i=1; i < (ssize_t) (argc-1); i++)
  {
    option=argv[i];
    if (IsWizardOption(option) != WizardFalse)
      switch (*(option+1))
      {
        case 'd':
        {
          if (LocaleCompare(option,"-debug") == 0)
            {
              LogEventType
                event_mask;

              i++;
              if (i == (ssize_t) argc)
                ThrowKeyringException(OptionError,"missing log event mask: "
                  "`%s'",option);
              event_mask=SetLogEventMask(argv[i]);
              if (event_mask == UndefinedEvents)
                ThrowKeyringException(OptionFatalError,"unrecognized log event "
                  "type: `%s'",argv[i]);
              break;
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        case 'e':
        {
          if (LocaleCompare("export",option+1) == 0)
            {
              if (*option == '+')
                break;
              i++;
              if (i == (ssize_t) argc)
                ThrowKeyringException(OptionError,"missing key id: `%s'",
                  option);
              if (id != (StringInfo *) NULL)
                id=DestroyStringInfo(id);
              id=HexStringToStringInfo(argv[i]);
              break;
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        case 'h':
        {
          if ((LocaleCompare("help",option+1) == 0) ||
              (LocaleCompare("-help",option+1) == 0))
            KeyringUsage();
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        case 'l':
        {
          if (LocaleCompare(option,"-list") == 0)
            {
              ssize_t
                list;

              if (*option == '+')
                break;
              i++;
              if (i == (ssize_t) argc)
                ThrowKeyringException(OptionError,"missing list type: `%s'",
                  option);
              if (LocaleCompare(argv[i],"configure") == 0)
                {
                  (void) ListConfigureInfo((FILE *) NULL,exception);
                  Exit(0);
                }
              list=ParseWizardOption(WizardListOptions,WizardFalse,argv[i]);
              if (list < 0)
                ThrowKeyringException(OptionFatalError,"unrecognized list "
                  "type: `%s'",argv[i]);
              (void) ListWizardOptions((FILE *) NULL,(WizardOption) list,
                exception);
              Exit(0);
              break;
            }
          if (LocaleCompare("log",option+1) == 0)
            {
              if (*option == '+')
                break;
              i++;
              if ((i == (ssize_t) argc) ||
                  (strchr(argv[i],'%') == (char *) NULL))
                ThrowKeyringException(OptionFatalError,"missing argument: `%s'",
                  option);
              break;
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        case 'v':
        {
          if (LocaleCompare(option,"-version") == 0)
            {
              (void) fprintf(stdout,"Version: %s\n",GetWizardVersion(
                (size_t *) NULL));
              (void) fprintf(stdout,"Copyright: %s\n\n",GetWizardCopyright());
              exit(0);
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        default:
        {
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
      }
    else
      sources++;  /* a source keyring */
  }
  if (id == (StringInfo *) NULL)
    ThrowKeyringException(OptionError,"missing key id: `%s'",filename);
  /*
    Export the key from the first source keyring that holds it (the default
    keyring when none is named) and import it into the destination keyring.
  */
  keyring_info=(KeyringInfo *) NULL;
  for (i=1; i < (ssize_t) (argc-1); i++)
  {
    option=argv[i];
    if (IsWizardOption(option) != WizardFalse)
      {
        if ((LocaleCompare("debug",option+1) == 0) ||
            (LocaleCompare("export",option+1) == 0) ||
            (LocaleCompare("list",option+1) == 0) ||
            (LocaleCompare("log",option+1) == 0))
          i++;  /* skip the option argument */
        continue;
      }
    keyring=option;
    keyring_info=AcquireKeyringInfo(keyring);
    SetKeyringId(keyring_info,id);
    if (ExportKeyringKey(keyring_info,exception) != WizardFalse)
      break;
    keyring_info=DestroyKeyringInfo(keyring_info);
  }
  if ((keyring_info == (KeyringInfo *) NULL) && (sources == 0))
    {
      keyring_info=AcquireKeyringInfo((const char *) NULL);
      SetKeyringId(keyring_info,id);
      if (ExportKeyringKey(keyring_info,exception) == WizardFalse)
        keyring_info=DestroyKeyringInfo(keyring_info);
    }
  if ((keyring_info == (KeyringInfo *) NULL) &&
      (GetExceptionSeverity(exception) < ErrorException))
    {
      char
        *hex_id;

      hex_id=StringInfoToHexString(id);
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "no such key `%s'",hex_id);
      hex_id=DestroyString(hex_id);
    }
  if (keyring_info != (KeyringInfo *) NULL)
    {
      SetKeyringPath(keyring_info,filename);
      status=ImportKeyringKey(keyring_info,exception);
      keyring_info=DestroyKeyringInfo(keyring_info);
    }
  id=DestroyStringInfo(id);
  /*
    Free resources.
  */
  DestroyKeyring();
  return(status);
}

static WizardBooleanType IsKeyringFile(const char *filename)
{
#define KeyringMagick  "\177SEE"
#define KeyringType  "keyring"

  ExceptionInfo
    *sans;

  size_t
    length;

  StringInfo
    *header,
    *type;

  struct stat
    properties;

  unsigned char
    *blob;

  WizardBooleanType
    status;

  /*
    Is this existing file a keyring?  Its keys cannot be recovered once it is
    overwritten.
  */
  if (strcmp(filename,"-") == 0)
    return(WizardFalse);
  if ((stat_utf8(filename,&properties) != 0) ||
      (S_ISREG(properties.st_mode) == 0))
    return(WizardFalse);
  header=GetWizardMagick((const unsigned char *) KeyringMagick,
    strlen(KeyringMagick));
  type=GetWizardMagick((const unsigned char *) KeyringType,strlen(KeyringType));
  ConcatenateStringInfo(header,type);
  type=DestroyStringInfo(type);
  sans=AcquireExceptionInfo();
  blob=(unsigned char *) FileToBlob(filename,GetStringInfoLength(header),
    &length,sans);
  sans=DestroyExceptionInfo(sans);
  status=WizardFalse;
  if (blob != (unsigned char *) NULL)
    {
      if ((length == GetStringInfoLength(header)) &&
          (memcmp(blob,GetStringInfoDatum(header),length) == 0))
        status=WizardTrue;
      blob=(unsigned char *) RelinquishWizardMemory(blob);
    }
  header=DestroyStringInfo(header);
  return(status);
}

WizardExport WizardBooleanType GenerateKeyring(int argc,char **argv,
  ExceptionInfo *exception)
{
#undef DestroyKeyring
#undef ThrowKeyringException
#define DestroyKeyring() \
{ \
  if (keyring != (char *) NULL) \
    keyring=DestroyString(keyring); \
  if (passphrase != (char *) NULL) \
    passphrase=DestroyString(passphrase); \
  for (i=0; i < (ssize_t) argc; i++) \
    argv[i]=DestroyString(argv[i]); \
  argv=(char **) RelinquishWizardMemory(argv); \
}
#define ThrowKeyringException(asperity,tag,context) \
{ \
  (void) ThrowWizardException(exception,GetWizardModule(),asperity,tag, \
    context); \
  DestroyKeyring(); \
  return(WizardFalse); \
}

  AuthenticateInfo
    *authenticate_info;

  char
    *hex_id,
    *keyring,
    *passphrase;

  const char
    *filename,
    *option;

  HashType
    key_hash;

  ssize_t
    i,
    type;

  WizardBooleanType
    status;

  /*
    Parse command-line options.
  */
  keyring=(char *) NULL;
  passphrase=(char *) NULL;
  key_hash=SHA2256Hash;
  filename=argv[argc-1];
  for (i=1; i < (ssize_t) (argc-1); i++)
  {
    option=argv[i];
    if (IsWizardOption(option) == WizardFalse)
      ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
        option);
    switch (*(option+1))
    {
      case 'd':
      {
        if (LocaleCompare(option,"-debug") == 0)
          {
            LogEventType
              event_mask;

            i++;
            if (i == (ssize_t) (argc-1))
              ThrowKeyringException(OptionError,"missing log event mask: "
                "`%s'",option);
            event_mask=SetLogEventMask(argv[i]);
            if (event_mask == UndefinedEvents)
              ThrowKeyringException(OptionFatalError,"unrecognized log event "
                "type: `%s'",argv[i]);
            break;
          }
        ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
          option);
        break;
      }
      case 'g':
      {
        if (LocaleCompare("generate",option+1) == 0)
          break;
        ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
          option);
        break;
      }
      case 'k':
      {
        if (LocaleCompare("key",option+1) == 0)
          {
            i++;
            if (i == (ssize_t) (argc-1))
              ThrowKeyringException(OptionError,"missing key hash: `%s'",
                option);
            type=ParseWizardOption(WizardHashOptions,WizardFalse,argv[i]);
            if (type <= (ssize_t) NoHash)
              ThrowKeyringException(OptionFatalError,"unrecognized key hash: "
                "`%s'",argv[i]);
            key_hash=(HashType) type;
            break;
          }
        if (LocaleCompare("keyring",option+1) == 0)
          {
            i++;
            if (i == (ssize_t) (argc-1))
              ThrowKeyringException(OptionError,"missing keyring filename: "
                "`%s'",option);
            if (keyring != (char *) NULL)
              keyring=DestroyString(keyring);
            keyring=ConstantString(argv[i]);
            break;
          }
        ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
          option);
        break;
      }
      case 'l':
      {
        if (LocaleCompare("log",option+1) == 0)
          {
            i++;
            if ((i == (ssize_t) (argc-1)) ||
                (strchr(argv[i],'%') == (char *) NULL))
              ThrowKeyringException(OptionFatalError,"missing argument: `%s'",
                option);
            break;
          }
        ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
          option);
        break;
      }
      case 'p':
      {
        if (LocaleCompare("passphrase",option+1) == 0)
          {
            i++;
            if (i == (ssize_t) (argc-1))
              ThrowKeyringException(OptionError,"missing passphrase filename: "
                "`%s'",option);
            if (passphrase != (char *) NULL)
              passphrase=DestroyString(passphrase);
            passphrase=ConstantString(argv[i]);
            break;
          }
        ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
          option);
        break;
      }
      default:
      {
        ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
          option);
        break;
      }
    }
  }
  if (IsWizardOption(filename) != WizardFalse)
    ThrowKeyringException(OptionError,"missing public key filename: `%s'",
      filename);
  if ((IsKeyringFile(filename) != WizardFalse) ||
      ((keyring != (char *) NULL) && (strcmp(keyring,filename) == 0)))
    ThrowKeyringException(FileError,"refusing to overwrite keyring: `%s'",
      filename);
  /*
    Generate the key pair: the private key goes to the keyring, the public key
    to the named file.
  */
  authenticate_info=AcquireAuthenticateInfo(PublicAuthenticateMethod,keyring,
    key_hash);
  if (passphrase != (char *) NULL)
    SetAuthenticatePassphrase(authenticate_info,passphrase);
  status=GenerateAuthenticateKeyPair(authenticate_info,filename,exception);
  if (status != WizardFalse)
    {
      hex_id=StringInfoToHexString(GetAuthenticateId(authenticate_info));
      (void) fprintf(stdout,"%s  %s\n",hex_id,filename);
      hex_id=DestroyString(hex_id);
    }
  authenticate_info=DestroyAuthenticateInfo(authenticate_info);
  DestroyKeyring();
  return(status);
}
#undef DestroyKeyring
#undef ThrowKeyringException

WizardExport WizardBooleanType KeyringCommand(int argc,char **argv,
  ExceptionInfo *exception)
{
#define DestroyKeyring() \
{ \
  for (i=0; i < (ssize_t) argc; i++) \
    argv[i]=DestroyString(argv[i]); \
  argv=(char **) RelinquishWizardMemory(argv); \
}
#define ThrowKeyringException(asperity,tag,context) \
{ \
  (void) ThrowWizardException(exception,GetWizardModule(),asperity,tag, \
    context); \
  DestroyKeyring(); \
  return(WizardFalse); \
}
#define ThrowInvalidArgumentException(option,argument) \
{ \
  (void) ThrowWizardException(exception,GetWizardModule(),OptionError, \
    "invalid argument: `%s': %s",argument,option); \
  DestroyKeyring(); \
  return(WizardFalse); \
}

  BlobInfo
    *keyring_blob;

  const char
    *option;

   ssize_t
    i;

  WizardBooleanType
    status;

  /*
    Parse command-line options.
  */
  if (argc == 2)
    {
      option=argv[1];
      if ((LocaleCompare("version",option+1) == 0) ||
          (LocaleCompare("-version",option+1) == 0))
        {
          (void) fprintf(stdout,"Version: %s\n",GetWizardVersion(
            (size_t *) NULL));
          (void) fprintf(stdout,"Copyright: %s\n\n",GetWizardCopyright());
          return(WizardTrue);
        }
    }
  if (argc < 2)
    KeyringUsage();
  status=ExpandFilenames(&argc,&argv);
  if (status == WizardFalse)
    ThrowKeyringException(ResourceError,"memory allocation failed: `%s'",
      strerror(errno));
  for (i=1; i < (argc-1); i++)
  {
    option=argv[i];
    if (LocaleCompare(option+1,"export") == 0)
      return(ExportKeyring(argc,argv,exception));  /* it releases argv */
    if (LocaleCompare(option+1,"generate") == 0)
      return(GenerateKeyring(argc,argv,exception));
  }
  /*
    Options that only print must not open (and truncate) their argument.
  */
  for (i=1; i < (ssize_t) argc; i++)
  {
    ssize_t
      list;

    option=argv[i];
    if ((LocaleCompare(option,"-help") == 0) ||
        (LocaleCompare(option,"--help") == 0))
      KeyringUsage();
    if (LocaleCompare(option,"-list") != 0)
      continue;
    i++;
    if (i == (ssize_t) argc)
      ThrowKeyringException(OptionError,"missing list type: `%s'",option);
    if (LocaleCompare(argv[i],"configure") == 0)
      {
        (void) ListConfigureInfo((FILE *) NULL,exception);
        Exit(0);
      }
    list=ParseWizardOption(WizardListOptions,WizardFalse,argv[i]);
    if (list < 0)
      ThrowKeyringException(OptionFatalError,"unrecognized list type: `%s'",
        argv[i]);
    (void) ListWizardOptions((FILE *) NULL,(WizardOption) list,exception);
    Exit(0);
  }
  if (IsKeyringFile(argv[argc-1]) != WizardFalse)
    ThrowKeyringException(FileError,"refusing to overwrite keyring: `%s'",
      argv[argc-1]);
  keyring_blob=OpenBlob(argv[argc-1],WriteBinaryBlobMode,WizardTrue,exception);
  if (keyring_blob == (BlobInfo *) NULL)
    {
      DestroyKeyring();
      return(WizardFalse);
    }
  (void) WriteBlobString(keyring_blob,"<?xml version=\"1.0\"?>\n");
  (void) WriteBlobString(keyring_blob,"<rdf:RDF xmlns:rdf=\""
    "http://www.w3.org/1999/02/22-rdf-syntax-ns#\"\n");
  (void) WriteBlobString(keyring_blob,"         xmlns:keyring=\""
    "https://wizard.imagemagick.org/keyring/1.0/\">\n");
  for (i=1; i < (ssize_t) (argc-1); i++)
  {
    option=argv[i];
    if (IsWizardOption(option) != WizardFalse)
      switch (*(option+1))
      {
        case 'd':
        {
          if (LocaleCompare(option,"-debug") == 0)
            {
              LogEventType
                event_mask;

              i++;
              if (i == (ssize_t) argc)
                ThrowKeyringException(OptionError,"missing log event mask: "
                  "`%s'",option);
              event_mask=SetLogEventMask(argv[i]);
              if (event_mask == UndefinedEvents)
                ThrowKeyringException(OptionFatalError,"unrecognized log event "
                  "type: `%s'",argv[i]);
              break;
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        case 'l':
        {
          if (LocaleCompare("log",option+1) == 0)
            {
              if (*option == '+')
                break;
              i++;
              if ((i == (ssize_t) argc) ||
                  (strchr(argv[i],'%') == (char *) NULL))
                ThrowKeyringException(OptionFatalError,"missing argument: `%s'",
                  option);
              break;
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        case 'v':
        {
          if (LocaleCompare(option,"-version") == 0)
            {
              (void) fprintf(stdout,"Version: %s\n",GetWizardVersion(
                (size_t *) NULL));
              (void) fprintf(stdout,"Copyright: %s\n\n",GetWizardCopyright());
              exit(0);
            }
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
        default:
        {
          ThrowKeyringException(OptionFatalError,"unrecognized option: `%s'",
            option);
          break;
        }
      }
    status=PrintKeyringProperties(argv[i],keyring_blob,exception);
  }
  if (argc == 2)
    status=PrintKeyringProperties((const char *) NULL,keyring_blob,exception);
  (void) WriteBlobString(keyring_blob,"</rdf:RDF>\n");
  if (CloseBlob(keyring_blob) == WizardFalse)
    status=WizardFalse;
  keyring_blob=DestroyBlob(keyring_blob);
  /*
    Free resources.
  */
  DestroyKeyring();
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%  M a i n                                                                    %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%
*/

static int WizardMain(int argc,char **argv)
{
  char
    *option;

  double
    elapsed_time,
    user_time;

  ExceptionInfo
    *exception;

   ssize_t
    i;

  TimerInfo
    *timer;

  unsigned int
    iterations;

  WizardBooleanType
    regard_warnings,
    status;

  WizardsToolkitGenesis(*argv);
  exception=AcquireExceptionInfo();
  iterations=1;
  status=WizardTrue;
  regard_warnings=WizardFalse;
  for (i=1; i < (ssize_t) (argc-1); i++)
  {
    option=argv[i];
    if ((strlen(option) == 1) || ((*option != '-') && (*option != '+')))
      continue;
    if (LocaleCompare("bench",option+1) == 0)
      iterations=(unsigned int) StringToUnsignedLong(argv[++i]);
    if (LocaleCompare("debug",option+1) == 0)
      (void) SetLogEventMask(argv[++i]);
    if (LocaleCompare("regard-warnings",option+1) == 0)
      regard_warnings=WizardTrue;
  }
  timer=(TimerInfo *) NULL;
  if (iterations > 1)
    timer=AcquireTimerInfo();
  for (i=0; i < (ssize_t) iterations; i++)
  {
    status=KeyringCommand(argc,argv,exception);
    if ((status == WizardFalse) ||
        (GetExceptionSeverity(exception) != UndefinedException))
      {
        if ((GetExceptionSeverity(exception) != UndefinedException) &&
            (GetExceptionSeverity(exception) < ErrorException) &&
            (regard_warnings == WizardFalse))
          status=WizardTrue;
        CatchException(exception);
      }
  }
  if (iterations > 1)
    {
      elapsed_time=GetElapsedTime(timer);
      user_time=GetUserTime(timer);
      (void) fprintf(stderr,"Performance: %ui %gips %0.3fu %.17g:%02g.%03g\n",
        iterations,1.0*iterations/elapsed_time,user_time,(double)
        (elapsed_time/60.0+0.5),floor(fmod(elapsed_time,60.0)),(double)
        (1000.0*(elapsed_time-floor(elapsed_time))+0.5));
      timer=DestroyTimerInfo(timer);
    }
  exception=DestroyExceptionInfo(exception);
  WizardsToolkitTerminus();
  return(status == WizardFalse ? 1 : 0);
}

#if !defined(WIZARDSTOOLKIT_WINDOWS_SUPPORT) || defined(__CYGWIN__) || defined(__MINGW32__) || defined(__MINGW64__)
int main(int argc,char **argv)
{
  return(WizardMain(argc,argv));
}
#else
int wmain(int argc,wchar_t *argv[])
{
  char
    **utf8;

  int
    status;

   int
    i;

  utf8=NTArgvToUTF8(argc,argv);
  status=WizardMain(argc,utf8);
  for (i=0; i < argc; i++)
    utf8[i]=DestroyString(utf8[i]);
  utf8=(char **) RelinquishWizardMemory(utf8);
  return(status);
}
#endif
