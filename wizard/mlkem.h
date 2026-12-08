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

  Wizard's Toolkit ML-KEM-1024 (FIPS 203) key encapsulation methods.
*/
#ifndef _WIZARDSTOOLKIT_MLKEM_H
#define _WIZARDSTOOLKIT_MLKEM_H

#include "wizard/string_.h"

#if defined(__cplusplus) || defined(c_plusplus)
extern "C" {
#endif

/*
  ML-KEM-1024 sizes in bytes.
*/
#define MLKEMCiphertextLength  1568
#define MLKEMPrivateKeyLength  3168
#define MLKEMPublicKeyLength  1568
#define MLKEMSeedLength  32
#define MLKEMSharedSecretLength  32

typedef struct _MLKEMInfo
  MLKEMInfo;

extern WizardExport const StringInfo
  *GetMLKEMCiphertext(const MLKEMInfo *),
  *GetMLKEMKeyId(const MLKEMInfo *),
  *GetMLKEMPrivateKey(const MLKEMInfo *),
  *GetMLKEMPublicKey(const MLKEMInfo *),
  *GetMLKEMSharedSecret(const MLKEMInfo *);

extern WizardExport MLKEMInfo
  *AcquireMLKEMInfo(void),
  *DestroyMLKEMInfo(MLKEMInfo *);

extern WizardExport WizardBooleanType
  DecapsulateMLKEM(MLKEMInfo *,const StringInfo *,const StringInfo *),
  EncapsulateMLKEM(MLKEMInfo *,const StringInfo *),
  EncapsulateMLKEMFromSeed(MLKEMInfo *,const StringInfo *,const StringInfo *),
  GenerateMLKEMKeys(MLKEMInfo *),
  GenerateMLKEMKeysFromSeed(MLKEMInfo *,const StringInfo *,const StringInfo *);

#if defined(__cplusplus) || defined(c_plusplus)
}
#endif

#endif
