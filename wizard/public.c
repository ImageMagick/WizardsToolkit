/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%                     PPPP   U   U  BBBB   L      IIIII   CCCC                %
%                     P   P  U   U  B   B  L        I    C                    %
%                     PPPP   U   U  BBBB   L        I    C                    %
%                     P      U   U  B   B  L        I    C                    %
%                     P       UUU   BBBB   LLLLL  IIIII   CCCC                %
%                                                                             %
%                                                                             %
%          Wizard's Toolkit Public Key (ML-KEM-1024) Authentication           %
%                                                                             %
%                               Software Design                               %
%                                   Cristy                                    %
%                                December 2026                                %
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
%  Public key authentication lets anyone holding a recipient's ML-KEM-1024
%  public key encipher content that only the recipient can decipher:
%
%    o GeneratePublicKeyPair() creates a key pair.  The public key is written
%      to a file (the raw 1568-byte FIPS 203 encoding) for distribution.  The
%      private key is wrapped with AES-256-CTR under a key derived from the
%      passphrase with PBKDF2 and stored in the keyring.  The key id is the
%      SHA3-256 hash of the public key.
%
%    o GeneratePublicKey() encapsulates a fresh shared secret to the
%      recipient's public key.  The content cipher key is derived from the
%      shared secret; the ML-KEM ciphertext ("encapsulation") and key id are
%      stored with the enciphered content.
%
%    o AuthenticatePublicKey() looks up the private key by id, unwraps it with
%      the passphrase, and decapsulates to recover the content cipher key.
%
%  Keys are derived with the NIST SP 800-108 counter-mode KDF, using HMAC with
%  the configured key hash as the PRF.
%
*/

/*
  Include declarations.
*/
#include "wizard/studio.h"
#include "wizard/blob-private.h"
#include "wizard/cipher.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/hmac.h"
#include "wizard/keyring.h"
#include "wizard/memory_.h"
#include "wizard/mlkem.h"
#include "wizard/passphrase.h"
#include "wizard/public.h"
#include "wizard/string_.h"

/*
  Define declarations.
*/
#define PublicCipherKeyLabel  "WizardsToolkit ML-KEM-1024 cipher key"
#define PublicWrapCipher  AESCipher
#define PublicWrapMode  CTRMode

/*
  Typedef declarations.
*/
struct _PublicInfo
{
  char
    *passphrase,
    *path;

  StringInfo
    *encapsulation,
    *id,
    *key;

  size_t
    key_length;

  KeyringInfo
    *keyring_info;

  CipherInfo
    *cipher_info;

  HMACInfo
    *hmac_info;

  MLKEMInfo
    *mlkem_info;

  time_t
    timestamp;

  size_t
    signature;
};

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e P u b l i c I n f o                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquirePublicInfo() allocates the PublicInfo structure.
%
%  The format of the AcquirePublicInfo method is:
%
%      PublicInfo *AcquirePublicInfo(const char *path,const HashType hash,
%        const size_t key_length)
%
%  A description of each parameter follows:
%
%    o path: The keyring path.
%
%    o hash: The hash type used to derive keys.
%
%    o key_length: The content cipher key length in bits.
%
*/
WizardExport PublicInfo *AcquirePublicInfo(const char *path,const HashType hash,
  const size_t key_length)
{
  PublicInfo
    *public_info;

  public_info=(PublicInfo *) AcquireWizardMemory(sizeof(*public_info));
  if (public_info == (PublicInfo *) NULL)
    ThrowWizardFatalError(AuthenticateDomain,MemoryError);
  (void) memset(public_info,0,sizeof(*public_info));
  public_info->key_length=key_length;
  public_info->keyring_info=AcquireKeyringInfo(path);
  public_info->cipher_info=AcquireCipherInfo(PublicWrapCipher,PublicWrapMode);
  public_info->hmac_info=AcquireHMACInfo(hash);
  public_info->mlkem_info=AcquireMLKEMInfo();
  public_info->timestamp=time((time_t *) NULL);
  public_info->signature=WizardSignature;
  return(public_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A u t h e n t i c a t e P u b l i c K e y                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AuthenticatePublicKey() returns WizardTrue if the caller holds the private
%  key for the content's key id and knows its passphrase.  On success the
%  content cipher key is recovered from the encapsulation.  The key id and
%  encapsulation must be set first.
%
%  The format of the AuthenticatePublicKey method is:
%
%      WizardBooleanType AuthenticatePublicKey(PublicInfo *public_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/

static StringInfo *DestroySensitiveStringInfo(StringInfo *string_info)
{
  /*
    Zeros a string before releasing it.
  */
  ResetStringInfo(string_info);
  return(DestroyStringInfo(string_info));
}

static StringInfo *DerivePublicKey(HMACInfo *hmac_info,const StringInfo *secret,
  const char *label,const StringInfo *context,const size_t length)
{
  const StringInfo
    *digest;

  size_t
    extent,
    i;

  StringInfo
    *key,
    *message;

  unsigned char
    *p;

  /*
    DerivePublicKey() implements the NIST SP 800-108 KDF in counter mode with
    HMAC as the PRF:

      K(i) = HMAC(secret, [i]_32 || label || 0x00 || context || [L]_32)

    and returns the first length/8 bytes of K(1) || K(2) || ...
  */
  extent=strlen(label);
  message=AcquireStringInfo(4+extent+1+GetStringInfoLength(context)+4);
  p=GetStringInfoDatum(message);
  (void) memcpy(p+4,label,extent);
  p[4+extent]=0x00;
  (void) memcpy(p+4+extent+1,GetStringInfoDatum(context),
    GetStringInfoLength(context));
  p+=4+extent+1+GetStringInfoLength(context);
  p[0]=(unsigned char) (length >> 24);
  p[1]=(unsigned char) (length >> 16);
  p[2]=(unsigned char) (length >> 8);
  p[3]=(unsigned char) length;
  key=AcquireStringInfo(0);
  p=GetStringInfoDatum(message);
  for (i=1; GetStringInfoLength(key) < (length/8); i++)
  {
    p[0]=(unsigned char) (i >> 24);
    p[1]=(unsigned char) (i >> 16);
    p[2]=(unsigned char) (i >> 8);
    p[3]=(unsigned char) i;
    ConstructHMAC(hmac_info,secret,message);
    digest=GetHMACDigest(hmac_info);
    ConcatenateStringInfo(key,digest);
  }
  SetStringInfoLength(key,length/8);
  message=DestroyStringInfo(message);
  return(key);
}

static StringInfo *GetPublicPhrase(const PublicInfo *public_info,
  ExceptionInfo *exception)
{
  /*
    Return the passphrase from the passphrase file, if one was given, otherwise it prompts for it.
  */
  if (public_info->passphrase == (char *) NULL)
    return(GetPassphrase(exception));
  return(FileToStringInfo(public_info->passphrase,~0,exception));
}

WizardExport WizardBooleanType AuthenticatePublicKey(PublicInfo *public_info,
  ExceptionInfo *exception)
{
  const StringInfo
    *id;

  StringInfo
    *phrase,
    *private_key,
    *wrap_key;

  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  if ((public_info->id == (StringInfo *) NULL) ||
      (public_info->encapsulation == (StringInfo *) NULL))
    return(WizardFalse);
  SetKeyringId(public_info->keyring_info,public_info->id);
  status=ExportKeyringKey(public_info->keyring_info,exception);
  if (status == WizardFalse)
    return(WizardFalse);
  phrase=GetPublicPhrase(public_info,exception);
  if (phrase == (StringInfo *) NULL)
    return(WizardFalse);
  /*
    Unwrap the private key.
  */
  wrap_key=DerivePassphraseKey(phrase,GetKeyringNonce(
    public_info->keyring_info),PassphraseKeyIterations,PassphraseKeyLength);
  phrase=DestroySensitiveStringInfo(phrase);
  SetCipherKey(public_info->cipher_info,wrap_key);
  wrap_key=DestroySensitiveStringInfo(wrap_key);
  SetCipherNonce(public_info->cipher_info,GetKeyringNonce(
    public_info->keyring_info));
  private_key=CloneStringInfo(GetKeyringKey(public_info->keyring_info));
  (void) DecipherCipher(public_info->cipher_info,private_key);
  /*
    A wrong passphrase yields a private key whose embedded public key does not
    hash to the embedded key id; DecapsulateMLKEM() rejects it.
  */
  status=DecapsulateMLKEM(public_info->mlkem_info,private_key,
    public_info->encapsulation);
  private_key=DestroySensitiveStringInfo(private_key);
  if (status == WizardFalse)
    return(WizardFalse);
  id=GetMLKEMKeyId(public_info->mlkem_info);
  if (CompareStringInfo(id,public_info->id) != 0)
    return(WizardFalse);
  if (public_info->key != (StringInfo *) NULL)
    public_info->key=DestroySensitiveStringInfo(public_info->key);
  public_info->key=DerivePublicKey(public_info->hmac_info,
    GetMLKEMSharedSecret(public_info->mlkem_info),PublicCipherKeyLabel,
    public_info->id,public_info->key_length);
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y P u b l i c I n f o                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyPublicInfo() zeros memory associated with the PublicInfo structure.
%
%  The format of the DestroyPublicInfo method is:
%
%      PublicInfo *DestroyPublicInfo(PublicInfo *public_info)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
*/
WizardExport PublicInfo *DestroyPublicInfo(PublicInfo *public_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  if (public_info->mlkem_info != (MLKEMInfo *) NULL)
    public_info->mlkem_info=DestroyMLKEMInfo(public_info->mlkem_info);
  if (public_info->hmac_info != (HMACInfo *) NULL)
    public_info->hmac_info=DestroyHMACInfo(public_info->hmac_info);
  if (public_info->cipher_info != (CipherInfo *) NULL)
    public_info->cipher_info=DestroyCipherInfo(public_info->cipher_info);
  if (public_info->keyring_info != (KeyringInfo *) NULL)
    public_info->keyring_info=DestroyKeyringInfo(public_info->keyring_info);
  if (public_info->key != (StringInfo *) NULL)
    public_info->key=DestroySensitiveStringInfo(public_info->key);
  if (public_info->id != (StringInfo *) NULL)
    public_info->id=DestroyStringInfo(public_info->id);
  if (public_info->encapsulation != (StringInfo *) NULL)
    public_info->encapsulation=DestroyStringInfo(public_info->encapsulation);
  if (public_info->path != (char *) NULL)
    public_info->path=DestroyString(public_info->path);
  if (public_info->passphrase != (char *) NULL)
    public_info->passphrase=DestroyString(public_info->passphrase);
  public_info->signature=(~WizardSignature);
  public_info=(PublicInfo *) RelinquishWizardMemory(public_info);
  return(public_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e n e r a t e P u b l i c K e y                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GeneratePublicKey() returns WizardTrue if a content cipher key is generated
%  for the recipient whose public key file was set with SetPublicKeyPath().
%  On success the cipher key, key id, and encapsulation are set.  No
%  passphrase is required.
%
%  The format of the GeneratePublicKey method is:
%
%      WizardBooleanType GeneratePublicKey(PublicInfo *public_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType GeneratePublicKey(PublicInfo *public_info,
  ExceptionInfo *exception)
{
  StringInfo
    *public_key;

  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  if ((public_info->key_length == 0) || ((public_info->key_length % 8) != 0))
    return(WizardFalse);
  if (public_info->path == (char *) NULL)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),OptionError,
        "public authentication requires the recipient's public key "
        "(see -public-key)");
      return(WizardFalse);
    }
  public_key=FileToStringInfo(public_info->path,~0,exception);
  if (public_key == (StringInfo *) NULL)
    return(WizardFalse);
  status=EncapsulateMLKEM(public_info->mlkem_info,public_key);
  public_key=DestroyStringInfo(public_key);
  if (status == WizardFalse)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "not a valid ML-KEM-1024 public key `%s'",public_info->path);
      return(WizardFalse);
    }
  if (public_info->id != (StringInfo *) NULL)
    public_info->id=DestroyStringInfo(public_info->id);
  public_info->id=CloneStringInfo(GetMLKEMKeyId(public_info->mlkem_info));
  if (public_info->encapsulation != (StringInfo *) NULL)
    public_info->encapsulation=DestroyStringInfo(public_info->encapsulation);
  public_info->encapsulation=CloneStringInfo(GetMLKEMCiphertext(
    public_info->mlkem_info));
  if (public_info->key != (StringInfo *) NULL)
    public_info->key=DestroySensitiveStringInfo(public_info->key);
  public_info->key=DerivePublicKey(public_info->hmac_info,
    GetMLKEMSharedSecret(public_info->mlkem_info),PublicCipherKeyLabel,
    public_info->id,public_info->key_length);
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e n e r a t e P u b l i c K e y P a i r                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GeneratePublicKeyPair() returns WizardTrue if an ML-KEM-1024 key pair is
%  generated, its passphrase-wrapped private key is added to the keyring, and
%  its public key is written to the given file.
%
%  The format of the GeneratePublicKeyPair method is:
%
%      WizardBooleanType GeneratePublicKeyPair(PublicInfo *public_info,
%        const char *filename,ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o filename: Write the public key to this file.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType GeneratePublicKeyPair(PublicInfo *public_info,
  const char *filename,ExceptionInfo *exception)
{
  BlobInfo
    *blob_info;

  const StringInfo
    *public_key;

  ssize_t
    count;

  StringInfo
    *nonce,
    *phrase,
    *private_key,
    *wrap_key;

  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,filename != (const char *) NULL);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  phrase=GetPublicPhrase(public_info,exception);
  if (phrase == (StringInfo *) NULL)
    return(WizardFalse);
  if (GenerateMLKEMKeys(public_info->mlkem_info) == WizardFalse)
    {
      phrase=DestroySensitiveStringInfo(phrase);
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to generate an ML-KEM-1024 key pair");
      return(WizardFalse);
    }
  if (public_info->id != (StringInfo *) NULL)
    public_info->id=DestroyStringInfo(public_info->id);
  public_info->id=CloneStringInfo(GetMLKEMKeyId(public_info->mlkem_info));
  /*
    Wrap the private key under a fresh nonce and a passphrase-derived key.
  */
  nonce=GenerateCipherNonce(public_info->cipher_info);
  wrap_key=DerivePassphraseKey(phrase,nonce,PassphraseKeyIterations,
    PassphraseKeyLength);
  phrase=DestroySensitiveStringInfo(phrase);
  SetCipherKey(public_info->cipher_info,wrap_key);
  wrap_key=DestroySensitiveStringInfo(wrap_key);
  SetCipherNonce(public_info->cipher_info,nonce);
  private_key=CloneStringInfo(GetMLKEMPrivateKey(public_info->mlkem_info));
  (void) EncipherCipher(public_info->cipher_info,private_key);
  SetKeyringId(public_info->keyring_info,public_info->id);
  SetKeyringKey(public_info->keyring_info,private_key);
  SetKeyringNonce(public_info->keyring_info,nonce);
  private_key=DestroySensitiveStringInfo(private_key);
  nonce=DestroyStringInfo(nonce);
  status=ImportKeyringKey(public_info->keyring_info,exception);
  if (status == WizardFalse)
    return(WizardFalse);
  /*
    Write the public key.
  */
  public_key=GetMLKEMPublicKey(public_info->mlkem_info);
  blob_info=OpenBlob(filename,WriteBinaryBlobMode,WizardFalse,exception);
  if (blob_info == (BlobInfo *) NULL)
    return(WizardFalse);
  count=WriteBlob(blob_info,GetStringInfoLength(public_key),
    GetStringInfoDatum(public_key));
  status=CloseBlob(blob_info);
  blob_info=DestroyBlob(blob_info);
  if ((count != (ssize_t) GetStringInfoLength(public_key)) ||
      (status == WizardFalse))
    {
      (void) ThrowWizardException(exception,GetWizardModule(),FileError,
        "unable to write public key `%s': %s",filename,strerror(errno));
      return(WizardFalse);
    }
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P u b l i c C i p h e r K e y                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPublicCipherKey() returns the content cipher key.
%
%  The format of the GetPublicCipherKey method is:
%
%      const StringInfo *GetPublicCipherKey(const PublicInfo *public_info)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
*/
WizardExport const StringInfo *GetPublicCipherKey(const PublicInfo *public_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  return(public_info->key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P u b l i c E n c a p s u l a t i o n                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPublicEncapsulation() returns the ML-KEM ciphertext that conveys the
%  content cipher key to the recipient.
%
%  The format of the GetPublicEncapsulation method is:
%
%      const StringInfo *GetPublicEncapsulation(const PublicInfo *public_info)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
*/
WizardExport const StringInfo *GetPublicEncapsulation(
  const PublicInfo *public_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  return(public_info->encapsulation);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P u b l i c I d                                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPublicId() returns the key id (the SHA3-256 hash of the public key).
%
%  The format of the GetPublicId method is:
%
%      const StringInfo *GetPublicId(const PublicInfo *public_info)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
*/
WizardExport const StringInfo *GetPublicId(const PublicInfo *public_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  return(public_info->id);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P u b l i c K e y L e n g t h                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPublicKeyLength() returns the content cipher key length in bits.
%
%  The format of the GetPublicKeyLength method is:
%
%      size_t GetPublicKeyLength(const PublicInfo *public_info)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
*/
WizardExport size_t GetPublicKeyLength(const PublicInfo *public_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  return(public_info->key_length);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t P u b l i c P a s s p h r a s e                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetPublicPassphrase() returns the passphrase filename.
%
%  The format of the GetPublicPassphrase method is:
%
%      const char *GetPublicPassphrase(const PublicInfo *public_info)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
*/
WizardExport const char *GetPublicPassphrase(const PublicInfo *public_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  return(public_info->passphrase);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t P u b l i c E n c a p s u l a t i o n                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetPublicEncapsulation() sets the ML-KEM ciphertext read from the
%  enciphered content.
%
%  The format of the SetPublicEncapsulation method is:
%
%      void SetPublicEncapsulation(PublicInfo *public_info,
%        const StringInfo *encapsulation)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o encapsulation: The encapsulation.
%
*/
WizardExport void SetPublicEncapsulation(PublicInfo *public_info,
  const StringInfo *encapsulation)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  if (public_info->encapsulation != (StringInfo *) NULL)
    public_info->encapsulation=DestroyStringInfo(public_info->encapsulation);
  public_info->encapsulation=CloneStringInfo(encapsulation);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t P u b l i c I d                                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetPublicId() sets the key id.
%
%  The format of the SetPublicId method is:
%
%      void SetPublicId(PublicInfo *public_info,const StringInfo *id)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o id: The key id.
%
*/
WizardExport void SetPublicId(PublicInfo *public_info,const StringInfo *id)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  if (public_info->id != (StringInfo *) NULL)
    public_info->id=DestroyStringInfo(public_info->id);
  public_info->id=CloneStringInfo(id);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t P u b l i c K e y L e n g t h                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetPublicKeyLength() sets the content cipher key length in bits.
%
%  The format of the SetPublicKeyLength method is:
%
%      void SetPublicKeyLength(PublicInfo *public_info,const size_t length)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o length: The key length in bits.
%
*/
WizardExport void SetPublicKeyLength(PublicInfo *public_info,
  const size_t length)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  public_info->key_length=length;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t P u b l i c K e y P a t h                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetPublicKeyPath() sets the path of the recipient's public key file.
%
%  The format of the SetPublicKeyPath method is:
%
%      void SetPublicKeyPath(PublicInfo *public_info,const char *path)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o path: The public key filename.
%
*/
WizardExport void SetPublicKeyPath(PublicInfo *public_info,const char *path)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  if (public_info->path != (char *) NULL)
    public_info->path=DestroyString(public_info->path);
  if (path != (const char *) NULL)
    public_info->path=ConstantString(path);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t P u b l i c P a s s p h r a s e                                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetPublicPassphrase() sets the passphrase filename.
%
%  The format of the SetPublicPassphrase method is:
%
%      void SetPublicPassphrase(PublicInfo *public_info,const char *passphrase)
%
%  A description of each parameter follows:
%
%    o public_info: The public info.
%
%    o passphrase: The passphrase filename.
%
*/
WizardExport void SetPublicPassphrase(PublicInfo *public_info,
  const char *passphrase)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,public_info != (PublicInfo *) NULL);
  WizardAssert(AuthenticateDomain,public_info->signature == WizardSignature);
  if (public_info->passphrase != (char *) NULL)
    public_info->passphrase=DestroyString(public_info->passphrase);
  if (passphrase != (const char *) NULL)
    public_info->passphrase=ConstantString(passphrase);
}
