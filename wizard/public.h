/*
  Copyright @ 1999 ImageMagick Studio LLC, a non-profit organization
  dedicated to making software imaging solutions freely available.

  You may not use this file except in compliance with the License.
  obtain a copy of the License at

    https://imagemagick.org/script/license.php

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  Wizard's Toolkit public key (ML-KEM-1024) authentication methods.
*/
#ifndef _WIZARDSTOOLKIT_PUBLIC_H
#define _WIZARDSTOOLKIT_PUBLIC_H

#include "wizard/exception.h"
#include "wizard/hash.h"
#include "wizard/string_.h"

#if defined(__cplusplus) || defined(c_plusplus)
extern "C" {
#endif

typedef struct _PublicInfo
  PublicInfo;

extern WizardExport const char
  *GetPublicPassphrase(const PublicInfo *);

extern WizardExport const StringInfo
  *GetPublicCipherKey(const PublicInfo *),
  *GetPublicEncapsulation(const PublicInfo *),
  *GetPublicId(const PublicInfo *);

extern WizardExport PublicInfo
  *AcquirePublicInfo(const char *,const HashType,const size_t),
  *DestroyPublicInfo(PublicInfo *);

extern WizardExport size_t
  GetPublicKeyLength(const PublicInfo *);

extern WizardExport void
  SetPublicEncapsulation(PublicInfo *,const StringInfo *),
  SetPublicId(PublicInfo *,const StringInfo *),
  SetPublicKeyLength(PublicInfo *,const size_t),
  SetPublicKeyPath(PublicInfo *,const char *),
  SetPublicPassphrase(PublicInfo *,const char *);

extern WizardExport WizardBooleanType
  AuthenticatePublicKey(PublicInfo *,ExceptionInfo *),
  GeneratePublicKey(PublicInfo *,ExceptionInfo *),
  GeneratePublicKeyPair(PublicInfo *,const char *,ExceptionInfo *);

#if defined(__cplusplus) || defined(c_plusplus)
}
#endif

#endif
