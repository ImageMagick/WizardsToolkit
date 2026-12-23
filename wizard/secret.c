/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%                  SSSSS  EEEEE   CCCC  RRRR   EEEEE  TTTTT                   %
%                  SS     E      C      R   R  E        T                     %
%                   SSS   EEE    C      RRRR   EEE      T                     %
%                     SS  E      C      R R    E        T                     %
%                  SSSSS  EEEEE   CCCC  R  R   EEEEE    T                     %
%                                                                             %
%                                                                             %
%               Wizard's Toolkit Secret Authentication Methods                %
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
%
*/

/*
  Include declarations.
*/
#include "wizard/studio.h"
#include "wizard/cipher.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/hmac.h"
#include "wizard/keyring.h"
#include "wizard/memory_.h"
#include "wizard/passphrase.h"
#include "wizard/random_.h"
#include "wizard/secret.h"
#include "wizard/string_.h"

/*
  Define declarations.
*/
#define SecretKeyCipher  AESCipher
#define SecretKeyMode  CTRMode
#define SecretKeyHash  SHA2256Hash
#define SecretRandomHash  SHA2256Hash

/*
  Typedef declarations.
*/
struct _SecretInfo
{
  char
    *passphrase;

  StringInfo
    *id,
    *key,
    *digest,
    *nonce;

  size_t
    key_length;

  KeyringInfo
    *keyring_info;

  CipherInfo
    *cipher_info;

  HMACInfo
    *hmac_info;

  RandomInfo
    *random_info;

  time_t
    timestamp;

  size_t
    signature;
};

static StringInfo *DestroySensitiveStringInfo(StringInfo *string_info)
{
  /*
    Zero keys and passphrases before releasing their memory.
  */
  ResetStringInfo(string_info);
  return(DestroyStringInfo(string_info));
}

/*
  Constant-time digest comparison so that authentication failures do not leak
  how many leading bytes of the HMAC matched.
*/
static WizardBooleanType SecretDigestsEqual(const StringInfo *alpha,
  const StringInfo *beta)
{
  const unsigned char
    *p,
    *q;

  size_t
    i,
    length;

  unsigned char
    difference;

  if ((alpha == (const StringInfo *) NULL) || (beta == (const StringInfo *) NULL))
    return(WizardFalse);
  length=GetStringInfoLength(alpha);
  if (length != GetStringInfoLength(beta))
    return(WizardFalse);
  p=GetStringInfoDatum(alpha);
  q=GetStringInfoDatum(beta);
  difference=0;
  for (i=0; i < length; i++)
    difference|=p[i] ^ q[i];
  return(difference == 0 ? WizardTrue : WizardFalse);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e S e c r e t I n f o                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireSecretInfo() allocates the SecretInfo structure.
%
%  The format of the AcquireSecretInfo method is:
%
%      SecretInfo *AcquireSecretInfo(const char *path,const HashType hash,
%        const size_t key_length)
%
%  A description of each parameter follows:
%
%    o path: The secret keyring path.
%
%    o hash: The hash type.
%
%    o key_length: The key length in bits.
*/
WizardExport SecretInfo *AcquireSecretInfo(const char *path,const HashType hash,
  const size_t key_length)
{
  SecretInfo
    *secret_info;

  secret_info=(SecretInfo *) AcquireWizardMemory(sizeof(*secret_info));
  if (secret_info == (SecretInfo *) NULL)
    ThrowWizardFatalError(AuthenticateDomain,MemoryError);
  (void) memset(secret_info,0,sizeof(*secret_info));
  secret_info->key_length=key_length;
  secret_info->keyring_info=AcquireKeyringInfo(path);
  secret_info->cipher_info=AcquireCipherInfo(SecretKeyCipher,SecretKeyMode);
  secret_info->nonce=GenerateCipherNonce(secret_info->cipher_info);
  secret_info->hmac_info=AcquireHMACInfo(hash);
  secret_info->random_info=AcquireRandomInfo(SecretRandomHash);
  secret_info->timestamp=time((time_t *) NULL);
  secret_info->signature=WizardSignature;
  return(secret_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A u t h e n t i c a t e S e c r e t K e y                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AuthenticateSecretKey() returns WizardTrue if the caller is authenticated.
%  On failure the recovered key material is destroyed.
%
%  The format of the AuthenticateSecretKey method is:
%
%      WizardBooleanType AuthenticateSecretKey(SecretInfo *secret_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType AuthenticateSecretKey(SecretInfo *secret_info,
  ExceptionInfo *exception)
{
  WizardBooleanType
    status;

  StringInfo
    *digest,
    *phrase,
    *wrap_key;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  if (secret_info->id == (StringInfo *) NULL)
    return(WizardFalse);
  SetKeyringId(secret_info->keyring_info,secret_info->id);
  status=ExportKeyringKey(secret_info->keyring_info,exception);
  if (status == WizardFalse)
    return(WizardFalse);
  if (secret_info->passphrase == (char *) NULL)
    phrase=GetPassphrase(exception);
  else
    phrase=FileToStringInfo(secret_info->passphrase,~0,exception);
  if (phrase == (StringInfo *) NULL)
    return(WizardFalse);
  wrap_key=DerivePassphraseKey(phrase,GetKeyringNonce(
    secret_info->keyring_info),PassphraseKeyIterations,PassphraseKeyLength);
  SetCipherKey(secret_info->cipher_info,wrap_key);
  wrap_key=DestroySensitiveStringInfo(wrap_key);
  SetCipherNonce(secret_info->cipher_info,GetKeyringNonce(
    secret_info->keyring_info));
  if (secret_info->key != (StringInfo *) NULL)
    secret_info->key=DestroySensitiveStringInfo(secret_info->key);
  secret_info->key=CloneStringInfo(GetKeyringKey(secret_info->keyring_info));
  (void) DecipherCipher(secret_info->cipher_info,secret_info->key);
  ConstructHMAC(secret_info->hmac_info,phrase,secret_info->key);
  phrase=DestroySensitiveStringInfo(phrase);
  digest=CloneStringInfo(GetHMACDigest(secret_info->hmac_info));
  status=SecretDigestsEqual(secret_info->id,digest);
  digest=DestroyStringInfo(digest);
  if (status == WizardFalse)
    secret_info->key=DestroySensitiveStringInfo(secret_info->key);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y S e c r e t I n f o                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroySecretInfo() zeros memory associated with the SecretInfo structure.
%
%  The format of the DestroySecretInfo method is:
%
%      SecretInfo *DestroySecretInfo(SecretInfo *secret_info)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
*/
WizardExport SecretInfo *DestroySecretInfo(SecretInfo *secret_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  if (secret_info->random_info != (RandomInfo *) NULL)
    secret_info->random_info=DestroyRandomInfo(secret_info->random_info);
  if (secret_info->hmac_info != (HMACInfo *) NULL)
    secret_info->hmac_info=DestroyHMACInfo(secret_info->hmac_info);
  if (secret_info->cipher_info != (CipherInfo *) NULL)
    secret_info->cipher_info=DestroyCipherInfo(secret_info->cipher_info);
  if (secret_info->keyring_info != (KeyringInfo *) NULL)
    secret_info->keyring_info=DestroyKeyringInfo(secret_info->keyring_info);
  if (secret_info->nonce != (StringInfo *) NULL)
    secret_info->nonce=DestroyStringInfo(secret_info->nonce);
  if (secret_info->key != (StringInfo *) NULL)
    secret_info->key=DestroySensitiveStringInfo(secret_info->key);
  if (secret_info->id != (StringInfo *) NULL)
    secret_info->id=DestroyStringInfo(secret_info->id);
  if (secret_info->digest != (StringInfo *) NULL)
    secret_info->digest=DestroyStringInfo(secret_info->digest);
  if (secret_info->passphrase != (char *) NULL)
    secret_info->passphrase=DestroyString(secret_info->passphrase);
  secret_info->signature=(~WizardSignature);
  secret_info=(SecretInfo *) RelinquishWizardMemory(secret_info);
  return(secret_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e n e r a t e S e c r e t K e y                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GenerateSecretKey() returns WizardTrue if a key is generated and successfully
%  added to the secret key ring.
%
%  The format of the GenerateSecretKey method is:
%
%      WizardBooleanType GenerateSecretKey(SecretInfo *secret_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType GenerateSecretKey(SecretInfo *secret_info,
  ExceptionInfo *exception)
{
  ExceptionInfo
    *sans;

  WizardBooleanType
    status;

  StringInfo
    *key,
    *phrase,
    *wrap_key;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  if ((secret_info->key_length == 0) || ((secret_info->key_length % 8) != 0))
    {
      (void) ThrowWizardException(exception,GetWizardModule(),OptionError,
        "invalid key length: %.17g bits",(double) secret_info->key_length);
      return(WizardFalse);
    }
  if (secret_info->passphrase == (char *) NULL)
    phrase=GetPassphrase(exception);
  else
    phrase=FileToStringInfo(secret_info->passphrase,~0,exception);
  if (phrase == (StringInfo *) NULL)
    return(WizardFalse);
  /*
    Use a fresh nonce for every key we wrap: reusing a CTR nonce under the same
    cipher key would reveal the XOR of the two wrapped keys.
  */
  if (secret_info->nonce != (StringInfo *) NULL)
    secret_info->nonce=DestroyStringInfo(secret_info->nonce);
  secret_info->nonce=GenerateCipherNonce(secret_info->cipher_info);
  sans=AcquireExceptionInfo();
  do
  {
    if (secret_info->key != (StringInfo *) NULL)
      secret_info->key=DestroySensitiveStringInfo(secret_info->key);
    secret_info->key=GetRandomKey(secret_info->random_info,
      secret_info->key_length/8);
    if (secret_info->key == (StringInfo *) NULL)
      {
        sans=DestroyExceptionInfo(sans);
        phrase=DestroySensitiveStringInfo(phrase);
        return(WizardFalse);
      }
    ConstructHMAC(secret_info->hmac_info,phrase,secret_info->key);
    if (secret_info->id != (StringInfo *) NULL)
      secret_info->id=DestroyStringInfo(secret_info->id);
    secret_info->id=CloneStringInfo(GetHMACDigest(secret_info->hmac_info));
    SetKeyringId(secret_info->keyring_info,secret_info->id);
    status=ExportKeyringKey(secret_info->keyring_info,sans);
  } while (status != WizardFalse);
  sans=DestroyExceptionInfo(sans);
  SetKeyringNonce(secret_info->keyring_info,secret_info->nonce);
  wrap_key=DerivePassphraseKey(phrase,GetKeyringNonce(
    secret_info->keyring_info),PassphraseKeyIterations,PassphraseKeyLength);
  SetCipherKey(secret_info->cipher_info,wrap_key);
  wrap_key=DestroySensitiveStringInfo(wrap_key);
  SetCipherNonce(secret_info->cipher_info,GetKeyringNonce(
    secret_info->keyring_info));
  key=CloneStringInfo(secret_info->key);
  (void) EncipherCipher(secret_info->cipher_info,key);
  SetKeyringKey(secret_info->keyring_info,key);
  status=ImportKeyringKey(secret_info->keyring_info,exception);
  phrase=DestroySensitiveStringInfo(phrase);
  key=DestroyStringInfo(key);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t S e c r e t I d                                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetSecretId() returns the secret id.
%
%  The format of the GetSecretId method is:
%
%      const StringInfo *GetSecretId(const SecretInfo *secret_info)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
*/
WizardExport const StringInfo *GetSecretId(const SecretInfo *secret_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  return(secret_info->id);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t S e c r e t K e y                                                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetSecretKey() returns the secret key.
%
%  The format of the GetSecretKey method is:
%
%      const StringInfo *GetSecretKey(const SecretInfo *secret_info)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
*/
WizardExport const StringInfo *GetSecretKey(const SecretInfo *secret_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  return(secret_info->key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t S e c r e t K e y L e n g t h                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetSecretKeyLength() returns the secret key length.
%
%  The format of the GetSecretKeyLength method is:
%
%      size_t GetSecretKeyLength(const SecretInfo *secret_info)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
*/
WizardExport size_t GetSecretKeyLength(const SecretInfo *secret_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  return(secret_info->key_length);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t S e c r e t P a s s p h r a s e                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetSecretPassphrase() returns the secret passphrase.
%
%  The format of the GetSecretPassphrase method is:
%
%      const char *GetSecretPassphrase(const SecretInfo *secret_info)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
*/
WizardExport const char *GetSecretPassphrase(const SecretInfo *secret_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  return(secret_info->passphrase);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t S e c r e t I d                                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetSecretId() sets the secret id.
%
%  The format of the SetSecretId method is:
%
%      void SetSecretId(SecretInfo *secret_info,const StringInfo *id)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
%    o id: The id.
%
*/
WizardExport void SetSecretId(SecretInfo *secret_info,const StringInfo *id)
{
  StringInfo
    *clone;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  clone=(StringInfo *) NULL;
  if (id != (const StringInfo *) NULL)
    clone=CloneStringInfo(id);
  if (secret_info->id != (StringInfo *) NULL)
    secret_info->id=DestroyStringInfo(secret_info->id);
  secret_info->id=clone;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t S e c r e t K e y L e n g t h                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetSecretKeyLength() sets the authentication method key length.
%
%  The format of the SetSecretKeyLength method is:
%
%      void SetSecretKeyLength(SecretInfo *secret_info,
%        const size_t key_length)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
%    o key_length: The key length in bits.
%
*/
WizardExport void SetSecretKeyLength(SecretInfo *secret_info,
  const size_t key_length)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  secret_info->key_length=key_length;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t S e c r e t P a s s p h r a s e                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetSecretPassphrase() sets the secret passphrase.
%
%  The format of the SetSecretPassphrase method is:
%
%      void SetSecretPassphrase(SecretInfo *secret_info,const char *passphrase)
%
%  A description of each parameter follows:
%
%    o secret_info: The secret info.
%
%    o passphrase: The passphrase.
%
*/
WizardExport void SetSecretPassphrase(SecretInfo *secret_info,
  const char *passphrase)
{
  char
    *copy;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,secret_info != (SecretInfo *) NULL);
  WizardAssert(AuthenticateDomain,secret_info->signature == WizardSignature);
  copy=(char *) NULL;
  if (passphrase != (const char *) NULL)
    copy=ConstantString(passphrase);
  if (secret_info->passphrase != (char *) NULL)
    secret_info->passphrase=DestroyString(secret_info->passphrase);
  secret_info->passphrase=copy;
}
