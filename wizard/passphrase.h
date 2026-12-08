/*
  Copyright @ 1999 ImageMagick Studio LLC, a non-profit organization
  dedicated to making software imaging solutions freely available.

  You may not use this file except in compliance with the License.
  obtain a copy of the License at

    https://imagemagick.org/script/license.php

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  Wizard the License for the specific language governing permissions and
  limitations under the License.

  Wizard's Toolkit passphrase methods.
*/
#ifndef _WIZARDSTOOLKIT_PASSPHRASE_H_
#define _WIZARDSTOOLKIT_PASSPHRASE_H_

#if defined(__cplusplus) || defined(c_plusplus)
extern "C" {
#endif

/*
  PBKDF2-HMAC-SHA256 iterations for passphrase-wrapped keys (OWASP 2023).
*/
#define PassphraseKeyIterations  600000
#define PassphraseKeyLength  32

extern WizardExport StringInfo
  *DerivePassphraseKey(const StringInfo *,const StringInfo *,const size_t,
    const size_t),
  *GetPassphrase(ExceptionInfo *exception);

#if defined(__cplusplus) || defined(c_plusplus)
}
#endif

#endif
