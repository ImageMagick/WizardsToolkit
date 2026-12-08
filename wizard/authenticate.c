/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%    AAA  U   U TTTTT H   H EEEEE N   N TTTTT IIIII  CCCC  AAA  TTTTT EEEEE   %
%   A   A U   U   T   H   H E     NN  N   T     I   C     A   A   T   E       %
%   AAAAA U   U   T   HHHHH EEE   N N N   T     I   C     AAAAA   T   EEE     %
%   A   A U   U   T   H   H E     N  NN   T     I   C     A   A   T   E       %
%   A   A  UUU    T   H   H EEEEE N   N   T   IIIII  CCCC A   A   T   EEEEE   %
%                                                                             %
%                                                                             %
%                   Wizard's Toolkit Authentication Methods                   %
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
#include "wizard/authenticate.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/memory_.h"
#include "wizard/public.h"
#include "wizard/secret.h"

/*
  Define declarations.
*/
#define PublicCipherKeyLength  512
#define SecretKeyLength  1024

/*
  Typedef declarations.
*/
struct _AuthenticateInfo
{
  AuthenticateMethod
    method;

  void
    *handle;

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
%   A c q u i r e A u t h e n t i c a t e I n f o                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireAuthenticateInfo() allocates the AuthenticateInfo structure.
%
%  The format of the AcquireAuthenticateInfo method is:
%
%      AuthenticateInfo *AcquireAuthenticateInfo(
%        const AuthenticateMethod method,const char *path,const HashType hash)
%
%  A description of each parameter follows:
%
%    o method: The authentication method.
%
%    o path: The keyring path.
%
%    o hash: The hash type.
%
*/
WizardExport AuthenticateInfo *AcquireAuthenticateInfo(
  const AuthenticateMethod method,const char *path,const HashType hash)
{
  AuthenticateInfo
    *authenticate_info;

  authenticate_info=(AuthenticateInfo *) AcquireWizardMemory(
    sizeof(*authenticate_info));
  if (authenticate_info == (AuthenticateInfo *) NULL)
    ThrowWizardFatalError(AuthenticateDomain,MemoryError);
  (void) memset(authenticate_info,0,sizeof(*authenticate_info));
  authenticate_info->method=method;
  switch (method)
  {
    case SecretAuthenticateMethod:
    {
      authenticate_info->handle=(void *) AcquireSecretInfo(path,
        hash,SecretKeyLength);
      break;
    }
    case PublicAuthenticateMethod:
    {
      authenticate_info->handle=(void *) AcquirePublicInfo(path,
        hash,PublicCipherKeyLength);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  if (authenticate_info->handle == (void *) NULL)
    {
      authenticate_info=(AuthenticateInfo *) RelinquishWizardMemory(
        authenticate_info);
      ThrowWizardFatalError(AuthenticateDomain,MemoryError);
    }
  authenticate_info->timestamp=time((time_t *) NULL);
  authenticate_info->signature=WizardSignature;
  return(authenticate_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A u t h e n t i c a t e K e y                                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AuthenticateKey() returns WizardTrue if the caller is authenticated.
%
%  The format of the AuthenticateKey method is:
%
%      WizardBooleanType AuthenticateKey(AuthenticateInfo *authenticate_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType AuthenticateKey(
  AuthenticateInfo *authenticate_info,ExceptionInfo *exception)
{
  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  status=WizardFalse;
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      status=AuthenticateSecretKey(secret_info,exception);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      status=AuthenticatePublicKey(public_info,exception);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y A u t h e n t i c a t e I n f o                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyAuthenticateInfo() zeros memory associated with the AuthenticateInfo
%  structure.
%
%  The format of the DestroyAuthenticateInfo method is:
%
%      AuthenticateInfo *DestroyAuthenticateInfo(
%        AuthenticateInfo *authenticate_info)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
*/
WizardExport AuthenticateInfo *DestroyAuthenticateInfo(
  AuthenticateInfo *authenticate_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  if (authenticate_info->handle != (void *) NULL)
    switch (authenticate_info->method)
    {
      case SecretAuthenticateMethod:
      {
        authenticate_info->handle=DestroySecretInfo((SecretInfo *)
          authenticate_info->handle);
        break;
      }
      case PublicAuthenticateMethod:
      {
        authenticate_info->handle=DestroyPublicInfo((PublicInfo *)
          authenticate_info->handle);
        break;
      }
      default:
        ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
    }
  authenticate_info->signature=(~WizardSignature);
  authenticate_info=(AuthenticateInfo *)
    RelinquishWizardMemory(authenticate_info);
  return(authenticate_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e n e r a t e A u t h e n t i c a t e K e y                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GenerateAuthenticateKey() returns WizardTrue if a secret key is generated and
%  successfully added to the secret key ring.
%
%  The format of the GenerateAuthenticateKey method is:
%
%      WizardBooleanType GenerateAuthenticateKey(
%        AuthenticateInfo *authenticate_info,ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType GenerateAuthenticateKey(
  AuthenticateInfo *authenticate_info,ExceptionInfo *exception)
{
  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  status=WizardFalse;
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      status=GenerateSecretKey(secret_info,exception);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      status=GeneratePublicKey(public_info,exception);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e n e r a t e A u t h e n t i c a t e K e y P a i r                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GenerateAuthenticateKeyPair() returns WizardTrue if a public/private key
%  pair is generated: the private key is added to the key ring and the public
%  key is written to the given file.  Only the public authentication method
%  has key pairs.
%
%  The format of the GenerateAuthenticateKeyPair method is:
%
%      WizardBooleanType GenerateAuthenticateKeyPair(
%        AuthenticateInfo *authenticate_info,const char *filename,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o filename: Write the public key to this file.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType GenerateAuthenticateKeyPair(
  AuthenticateInfo *authenticate_info,const char *filename,
  ExceptionInfo *exception)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  WizardAssert(AuthenticateDomain,exception != (ExceptionInfo *) NULL);
  if (authenticate_info->method != PublicAuthenticateMethod)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),OptionError,
        "key pairs require the public authentication method");
      return(WizardFalse);
    }
  return(GeneratePublicKeyPair((PublicInfo *) authenticate_info->handle,
    filename,exception));
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t A u t h e n t i c a t e E n c a p s u l a t i o n                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetAuthenticateEncapsulation() returns the key encapsulation that conveys
%  the cipher key to the recipient, or NULL if the authentication method does
%  not use one.
%
%  The format of the GetAuthenticateEncapsulation method is:
%
%      const StringInfo *GetAuthenticateEncapsulation(
%        const AuthenticateInfo *authenticate_info)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
*/
WizardExport const StringInfo *GetAuthenticateEncapsulation(
  const AuthenticateInfo *authenticate_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  if (authenticate_info->method != PublicAuthenticateMethod)
    return((const StringInfo *) NULL);
  return(GetPublicEncapsulation((PublicInfo *) authenticate_info->handle));
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t A u t h e n t i c a t e I d                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetAuthenticateId() returns the authentication id.
%
%  The format of the GetAuthenticateId method is:
%
%      const StringInfo *GetAuthenticateId(
%        const AuthenticateInfo *authenticate_info)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
*/
WizardExport const StringInfo *GetAuthenticateId(
  const AuthenticateInfo *authenticate_info)
{
  const StringInfo
    *id=(const StringInfo *) NULL;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      id=GetSecretId(secret_info);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      id=GetPublicId(public_info);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  return(id);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t A u t h e n t i c a t e K e y                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetAuthenticateKey() returns the authenticate key.
%
%  The format of the GetAuthenticateKey method is:
%
%      const StringInfo *GetAuthenticateKey(
%        const AuthenticateInfo *authenticate_info)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
*/
WizardExport const StringInfo *GetAuthenticateKey(
  const AuthenticateInfo *authenticate_info)
{
  const StringInfo
    *key=(const StringInfo *) NULL;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      key=GetSecretKey(secret_info);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      key=GetPublicCipherKey(public_info);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  return(key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t A u t h e n t i c a t e K e y L e n g t h                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetAuthenticateKeyLength() returns the authenticate key length.
%
%  The format of the GetAuthenticateKeyLength method is:
%
%      size_t GetAuthenticateKeyLength(
%        const AuthenticateInfo *authenticate_info)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
*/
WizardExport size_t GetAuthenticateKeyLength(
  const AuthenticateInfo *authenticate_info)
{
  size_t
    key_length=0;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      key_length=GetSecretKeyLength(secret_info);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      key_length=GetPublicKeyLength(public_info);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  return(key_length);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t A u t h e n t i c a t e P a s s p h r a s e                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetAuthenticatePassphrase() returns the authentication passphrase.
%
%  The format of the GetAuthenticatePassphrase method is:
%
%      const char *GetAuthenticatePassphrase(
%        const AuthenticateInfo *authenticate_info)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
*/
WizardExport const char *GetAuthenticatePassphrase(
  const AuthenticateInfo *authenticate_info)
{
  const char
    *passphrase=(const char *) NULL;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      passphrase=GetSecretPassphrase(secret_info);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      passphrase=GetPublicPassphrase(public_info);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
  return(passphrase);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t A u t h e n t i c a t e E n c a p s u l a t i o n                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetAuthenticateEncapsulation() sets the key encapsulation read from the
%  enciphered content.  It is ignored by methods that do not use one.
%
%  The format of the SetAuthenticateEncapsulation method is:
%
%      void SetAuthenticateEncapsulation(AuthenticateInfo *authenticate_info,
%        const StringInfo *encapsulation)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o encapsulation: The encapsulation.
%
*/
WizardExport void SetAuthenticateEncapsulation(
  AuthenticateInfo *authenticate_info,const StringInfo *encapsulation)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  if (authenticate_info->method == PublicAuthenticateMethod)
    SetPublicEncapsulation((PublicInfo *) authenticate_info->handle,
      encapsulation);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t A u t h e n t i c a t e I d                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetAuthenticateId() sets the authentication id.
%
%  The format of the SetAuthenticateId method is:
%
%      void SetAuthenticateId(AuthenticateInfo *authenticate_info,
%        const StringInfo *id)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authentication info.
%
%    o id: The id.
%
*/
WizardExport void SetAuthenticateId(AuthenticateInfo *authenticate_info,
  const StringInfo *id)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      SetSecretId(secret_info,id);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      SetPublicId(public_info,id);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t A u t h e n t i c a t e K e y L e n g t h                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetAuthenticateKeyLength() sets the authentication method key length.
%
%  The format of the SetAuthenticateKeyLength method is:
%
%      void SetAuthenticateKeyLength(AuthenticateInfo *authenticate_info,
%        const size_t key_length)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o key_length: The key length in bits.
%
*/
WizardExport void SetAuthenticateKeyLength(AuthenticateInfo *authenticate_info,
  const size_t key_length)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      SetSecretKeyLength(secret_info,key_length);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      SetPublicKeyLength(public_info,key_length);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t A u t h e n t i c a t e P a s s p h r a s e                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetAuthenticatePassphrase() sets the authentication passphrase.
%
%  The format of the SetAuthenticatePassphrase method is:
%
%      void SetAuthenticatePassphrase(AuthenticateInfo *authenticate_info,
%        const char *passphrase)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o passphrase: The passphrase.
%
*/
WizardExport void SetAuthenticatePassphrase(AuthenticateInfo *authenticate_info,
  const char *passphrase)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  switch (authenticate_info->method)
  {
    case SecretAuthenticateMethod:
    {
      SecretInfo
        *secret_info;

      secret_info=(SecretInfo *) authenticate_info->handle;
      SetSecretPassphrase(secret_info,passphrase);
      break;
    }
    case PublicAuthenticateMethod:
    {
      PublicInfo
        *public_info;

      public_info=(PublicInfo *) authenticate_info->handle;
      SetPublicPassphrase(public_info,passphrase);
      break;
    }
    default:
      ThrowWizardFatalError(AuthenticateDomain,EnumerateError);
  }
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t A u t h e n t i c a t e P u b l i c K e y                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetAuthenticatePublicKey() sets the path of the recipient's public key file.
%  It is ignored by methods that do not use one.
%
%  The format of the SetAuthenticatePublicKey method is:
%
%      void SetAuthenticatePublicKey(AuthenticateInfo *authenticate_info,
%        const char *path)
%
%  A description of each parameter follows:
%
%    o authenticate_info: The authenticate info.
%
%    o path: The public key filename.
%
*/
WizardExport void SetAuthenticatePublicKey(AuthenticateInfo *authenticate_info,
  const char *path)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,
    authenticate_info != (AuthenticateInfo *) NULL);
  WizardAssert(AuthenticateDomain,
    authenticate_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,
    authenticate_info->handle != (void *) NULL);
  if (authenticate_info->method == PublicAuthenticateMethod)
    SetPublicKeyPath((PublicInfo *) authenticate_info->handle,path);
}
