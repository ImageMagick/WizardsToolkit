/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%                   CCCC  H   H   AAA    CCCC  H   H   AAA                    %
%                  C      H   H  A   A  C      H   H  A   A                   %
%                  C      HHHHH  AAAAA  C      HHHHH  AAAAA                   %
%                  C      H   H  A   A  C      H   H  A   A                   %
%                   CCCC  H   H  A   A   CCCC  H   H  A   A                   %
%                                                                             %
%                                                                             %
%                   Wizard's Toolkit Chacha Cipher Methods                    %
%                                                                             %
%                               Software Design                               %
%                                   Cristy                                    %
%                                 March 2009                                  %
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
#include "wizard/studio.h"
#include "wizard/chacha.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/memory_.h"

/*
  Typedef declarations.
*/
struct _ChachaInfo
{
  unsigned int
    blocksize,
    key[16];

  ssize_t
    rounds;

  time_t
    timestamp;

  size_t
    signature;
};

/*
  Define declarations.
*/
#define ChachaBlocksize  64
#define PushChachaWord(p) \
  (((unsigned int) ((p)[0]) <<  0) | \
   ((unsigned int) ((p)[1]) <<  8) | \
   ((unsigned int) ((p)[2]) << 16) | \
   ((unsigned int) ((p)[3]) << 24))

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e C h a c h a I n f o                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireChachaInfo() allocate the ChachaInfo structure.
%
%  The format of the AcquireChachaInfo method is:
%
%      ChachaInfo *AcquireChachaInfo(void)
%
*/
WizardExport ChachaInfo *AcquireChachaInfo(void)
{
  ChachaInfo
    *chacha_info;

  chacha_info=(ChachaInfo *) AcquireWizardMemory(sizeof(*chacha_info));
  if (chacha_info == (ChachaInfo *) NULL)
    ThrowWizardFatalError(CipherDomain,MemoryError);
  (void) memset(chacha_info,0,sizeof(*chacha_info));
  chacha_info->blocksize=ChachaBlocksize;
  chacha_info->timestamp=time((time_t *) NULL);
  chacha_info->signature=WizardSignature;
  return(chacha_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e c i p h e r C h a c h a B l o c k                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DecipherChachaBlock() is the same keystream function as
%  EncipherChachaBlock(): the CTR, CFB, and OFB modes only ever run the block
%  function forward.
%
%  The format of the DecipherChachaBlock method is:
%
%     void DecipherChacha(ChachaInfo *chacha_info,
%       const unsigned char *ciphertext,unsigned char *plaintext)
%
%  A description of each parameter follows:
%
%    o chacha_info: The cipher context.
%
%    o ciphertext: The cipher text.
%
%    o plainttext: The plaint text.
%
*/
WizardExport void DecipherChachaBlock(ChachaInfo *chacha_info,
  const unsigned char *ciphertext,unsigned char *plaintext)
{
  EncipherChachaBlock(chacha_info,ciphertext,plaintext);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y C h a c h a I n f o                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyChachaInfo() zeros memory associated with the ChachaInfo structure.
%
%  The format of the DestroyChachaInfo method is:
%
%      ChachaInfo *DestroyChachaInfo(ChachaInfo *chacha_info)
%
%  A description of each parameter follows:
%
%    o chacha_info: The cipher context.
%
*/
WizardExport ChachaInfo *DestroyChachaInfo(ChachaInfo *chacha_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(CipherDomain,chacha_info != (ChachaInfo *) NULL);
  WizardAssert(CipherDomain,chacha_info->signature == WizardSignature);
  (void) ResetWizardMemory(chacha_info->key,0,sizeof(chacha_info->key));
  chacha_info->signature=(~WizardSignature);
  chacha_info=(ChachaInfo *) RelinquishWizardMemory(chacha_info);
  return(chacha_info);
}

/*
  ChachaRounds() applies the ChaCha20 block function (RFC 8439 section 2.3) to
  a 16-word state and writes the 64-byte serialized keystream block.
*/
static void ChachaRounds(const unsigned int *state,unsigned char *keystream)
{
#define ChachaAdd(v,w)  ((unsigned int) ((v)+(w)) & 0xFFFFFFFFU)
#define ChachaQuarterRound(a,b,c,d) \
{ \
  a=ChachaAdd(a,b); d=ChachaRotate((d) ^ (a),16); \
  c=ChachaAdd(c,d); b=ChachaRotate((b) ^ (c),12); \
  a=ChachaAdd(a,b); d=ChachaRotate((d) ^ (a), 8); \
  c=ChachaAdd(c,d); b=ChachaRotate((b) ^ (c), 7); \
}
#define ChachaRotate(v,n) \
  (((unsigned int) ((v) << (n)) & 0xFFFFFFFFU) | ((v) >> (32-(n))))
#define PopChachaWord(p,v) \
{ \
  (p)[0]=((unsigned char) (((v) >>  0) & 0xff)); \
  (p)[1]=((unsigned char) (((v) >>  8) & 0xff)); \
  (p)[2]=((unsigned char) (((v) >> 16) & 0xff)); \
  (p)[3]=((unsigned char) (((v) >> 24) & 0xff)); \
}

  ssize_t
    i;

  unsigned int
    x[16];

  for (i=0; i < 16; i++)
    x[i]=state[i];
  for (i=20; i > 0; i-=2)
  {
    ChachaQuarterRound(x[0],x[4],x[8],x[12]);
    ChachaQuarterRound(x[1],x[5],x[9],x[13]);
    ChachaQuarterRound(x[2],x[6],x[10],x[14]);
    ChachaQuarterRound(x[3],x[7],x[11],x[15]);
    ChachaQuarterRound(x[0],x[5],x[10],x[15]);
    ChachaQuarterRound(x[1],x[6],x[11],x[12]);
    ChachaQuarterRound(x[2],x[7],x[8],x[13]);
    ChachaQuarterRound(x[3],x[4],x[9],x[14]);
  }
  for (i=0; i < 16; i++)
  {
    x[i]=ChachaAdd(x[i],state[i]);
    PopChachaWord(keystream+4*i,x[i]);
  }
  /*
    Reset registers.
  */
  (void) ResetWizardMemory(x,0,sizeof(x));
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   E n c i p h e r C h a c h a B l o c k                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  EncipherChachaBlock() is the ChaCha20 block function used as the keystream
%  generator of the CTR, CFB, and OFB cipher modes.  The last 16 bytes of the
%  input block (the low-order end of the counter that the CTR mode increments)
%  supply state words 12-15, the block counter and nonce of RFC 8439, and the
%  output is the 64-byte ChaCha20 keystream block for that counter and nonce.
%
%  ChaCha20 is a stream cipher, not a block cipher: this function has no
%  inverse, so it cannot be used with the CBC or ECB modes.
%
%  The format of the EncipherChachaBlock method is:
%
%      void EncipherChachaBlock(ChachaInfo *chacha_info,
%        const unsigned char *plaintext,unsigned char *ciphertext)
%
%  A description of each parameter follows:
%
%    o chacha_info: The cipher context.
%
%    o plaintext: The counter block.
%
%    o ciphertext: The keystream block.
%
*/
WizardExport void EncipherChachaBlock(ChachaInfo *chacha_info,
  const unsigned char *plaintext,unsigned char *ciphertext)
{
  unsigned int
    state[16];

  ssize_t
    i;

  for (i=0; i < 12; i++)
    state[i]=chacha_info->key[i];
  state[12]=PushChachaWord(plaintext+48);
  state[13]=PushChachaWord(plaintext+52);
  state[14]=PushChachaWord(plaintext+56);
  state[15]=PushChachaWord(plaintext+60);
  ChachaRounds(state,ciphertext);
  (void) ResetWizardMemory(state,0,sizeof(state));
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t C h a c h a B l o c k s i z e                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetChachaBlocksize() returns the Chacha blocksize.
%
%  The format of the GetChachaBlocksize method is:
%
%      unsigned int *GetChachaBlocksize(const ChachaInfo *chacha_info)
%
%  A description of each parameter follows:
%
%    o chacha_info: The aes info.
%
*/
WizardExport unsigned int GetChachaBlocksize(const ChachaInfo *chacha_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(CipherDomain,chacha_info != (ChachaInfo *) NULL);
  WizardAssert(CipherDomain,chacha_info->signature == WizardSignature);
  return(chacha_info->blocksize);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t C h a c h a K e y                                                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetChachaKey() sets the key for the Chacha cipher.  The key length is
%  specified in bits.  Valid values are 128, 192, or 256 requiring a key buffer
%  length in bytes of 16, 24, and 32 respectively.
%
%  The format of the SetChachaKey method is:
%
%      SetChachaKey(ChachaInfo *chacha_info,const StringInfo *key)
%
%  A description of each parameter follows:
%
%    o chacha_info: The cipher context.
%
%    o key: The key.
%
*/
WizardExport void SetChachaKey(ChachaInfo *chacha_info,const StringInfo *key)
{
  const char
    *constants;

  static const char
    sigma[17] = "expand 32-byte k",
    tau[17] = "expand 16-byte k";

  unsigned char
    *datum;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(CipherDomain,chacha_info != (ChachaInfo *) NULL);
  WizardAssert(CipherDomain,chacha_info->signature == WizardSignature);
  WizardAssert(CipherDomain,key != (StringInfo *) NULL);
  (void) ResetWizardMemory(chacha_info->key,0,sizeof(chacha_info->key));
  datum=GetStringInfoDatum(key);
  if (GetStringInfoLength(key) >= 4)
    chacha_info->key[4]=PushChachaWord(datum+0);
  if (GetStringInfoLength(key) >= 8)
    chacha_info->key[5]=PushChachaWord(datum+4);
  if (GetStringInfoLength(key) >= 12)
    chacha_info->key[6]=PushChachaWord(datum+8);
  if (GetStringInfoLength(key) >= 16)
    chacha_info->key[7]=PushChachaWord(datum+12);
  constants=tau;
  if ((8*GetStringInfoLength(key)) == 256)
    {
      datum+=16;
      constants=sigma;
    }
  if (GetStringInfoLength(key) >= 4)
    chacha_info->key[8]=PushChachaWord(datum+0);
  if (GetStringInfoLength(key) >= 8)
    chacha_info->key[9]=PushChachaWord(datum+4);
  if (GetStringInfoLength(key) >= 12)
    chacha_info->key[10]=PushChachaWord(datum+8);
  if (GetStringInfoLength(key) >= 16)
    chacha_info->key[11]=PushChachaWord(datum+12);
  chacha_info->key[0]=PushChachaWord(constants+0);
  chacha_info->key[1]=PushChachaWord(constants+4);
  chacha_info->key[2]=PushChachaWord(constants+8);
  chacha_info->key[3]=PushChachaWord(constants+12);
  chacha_info->key[12]=0;  /* we don't use counter in key */
  chacha_info->key[13]=0;  /* we don't use counter in key */
  chacha_info->key[14]=0;
  chacha_info->key[15]=0;
  /*
    Reset registers.
  */
  constants=(const char *) NULL;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t C h a c h a N o n c e                                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetChachaNonce() sets the nonce for the Chacha cipher.  The nonce must be
%  at least 8 bytes.  The counter can be NULL, if not it must be at least
%  8 bytes.
%
%  The format of the SetChachaKey method is:
%
%      SetChachaKey(ChachaInfo *chacha_info,const unsigned char *nonce,
%        const unsigned char *counter)
%
%  A description of each parameter follows:
%
%    o chacha_info: The cipher context.
%
%    o nonce: The nonce.
%
%    o counter: The counter.
%
*/
WizardExport void SetChachaNonce(ChachaInfo *chacha_info,
  const unsigned char *nonce,const unsigned char *counter)
{
  WizardAssert(CipherDomain,chacha_info != (ChachaInfo *) NULL);
  WizardAssert(CipherDomain,chacha_info->signature == WizardSignature);
  WizardAssert(CipherDomain,nonce != (const unsigned char *) NULL);
  chacha_info->key[12]=counter == (unsigned char *) NULL ? 0 :
    PushChachaWord(counter+0);
  chacha_info->key[13]=counter == (unsigned char *) NULL ? 0 :
    PushChachaWord(counter+4);
  chacha_info->key[14]=PushChachaWord(nonce+0);
  chacha_info->key[15]=PushChachaWord(nonce+4);
}
