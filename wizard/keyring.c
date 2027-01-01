/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%               K   K  EEEEE  Y   Y  RRRR   IIIII  N   N   GGGG               %
%               K  K   E       Y Y   R   R    I    NN  N  G                   %
%               KKK    EEE      Y    RRRR     I    N N N  G GGG               %
%               K  K   E        Y    R R      I    N  NN  G   G               %
%               K   K  EEEEE    Y    R  R   IIIII  N   N   GGGG               %
%                                                                             %
%                                                                             %
%                      Wizard's Toolkit Keyring Methods                       %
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
#include "wizard/blob-private.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/file.h"
#include "wizard/keyring.h"
#include "wizard/magick.h"
#include "wizard/memory_.h"
#include "wizard/nt-base.h"
#include "wizard/utility.h"
#include "wizard/xml-tree.h"
#include "wizard/xml-tree-private.h"

/*
  Define declarations.
*/
#define KeyringFilename  "keyring.xdm"
#define KeyringFiletype  "keyring"
#define KeyringProtocolMajorVersion  1
#define KeyringProtocolMinorVersion  2
#define KeyringSupportedMinorVersion  2  /* PBKDF2-wrapped keys */
#define KeyringMaxFieldLength  1048576UL

/*
  Typedef declarations.
*/
struct _KeyringInfo
{
  char
    *path;

  StringInfo
    *id,
    *key,
    *nonce;

  unsigned short
    protocol_major,
    protocol_minor;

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
%   R e s e t K e y r i n g R e c o r d                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ResetKeyringRecord() releases the id, key, and nonce held by a keyring record.
%
%  The format of the ResetKeyringRecord method is:
%
%      void ResetKeyringRecord(KeyringInfo *record)
%
%  A description of each parameter follows:
%
%    o record: The keyring record.
%
*/
static void ResetKeyringRecord(KeyringInfo *record)
{
  if (record->nonce != (StringInfo *) NULL)
    record->nonce=DestroyStringInfo(record->nonce);
  if (record->key != (StringInfo *) NULL)
    record->key=DestroyStringInfo(record->key);
  if (record->id != (StringInfo *) NULL)
    record->id=DestroyStringInfo(record->id);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   R e a d K e y r i n g F i e l d                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ReadKeyringField() reads one length-prefixed field from the keyring file.
%  It returns NULL if the field is truncated or its length is implausible (a
%  corrupt or hostile keyring must not be able to force a huge allocation).
%
%  The format of the ReadKeyringField method is:
%
%      StringInfo *ReadKeyringField(FileInfo *file_info)
%
%  A description of each parameter follows:
%
%    o file_info: The keyring file.
%
*/
static StringInfo *ReadKeyringField(FileInfo *file_info)
{
  size_t
    length;

  StringInfo
    *field;

  length=0;
  if (ReadFile32Bits(file_info,&length) == WizardFalse)
    return((StringInfo *) NULL);
  if (length > KeyringMaxFieldLength)
    return((StringInfo *) NULL);
  field=AcquireStringInfo(length);
  if (ReadFileChunk(file_info,GetStringInfoDatum(field),
      GetStringInfoLength(field)) == WizardFalse)
    field=DestroyStringInfo(field);
  return(field);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   R e a d K e y r i n g H e a d e r                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ReadKeyringHeader() reads and verifies the keyring magick and file type.
%
%  The format of the ReadKeyringHeader method is:
%
%      WizardBooleanType ReadKeyringHeader(FileInfo *file_info)
%
%  A description of each parameter follows:
%
%    o file_info: The keyring file.
%
*/
static WizardBooleanType ReadKeyringHeader(FileInfo *file_info)
{
  StringInfo
    *filetype,
    *magick,
    *target;

  WizardStatusType
    status;

  magick=GetWizardMagick(WizardMagick,sizeof(WizardMagick));
  target=CloneStringInfo(magick);
  status=ReadFileChunk(file_info,GetStringInfoDatum(target),
    GetStringInfoLength(target));
  if ((status != WizardFalse) && (CompareStringInfo(target,magick) != 0))
    status=WizardFalse;
  target=DestroyStringInfo(target);
  magick=DestroyStringInfo(magick);
  if (status == WizardFalse)
    return(WizardFalse);
  filetype=GetWizardMagick((unsigned char *) KeyringFiletype,
    strlen(KeyringFiletype));
  target=CloneStringInfo(filetype);
  status=ReadFileChunk(file_info,GetStringInfoDatum(target),
    GetStringInfoLength(target));
  if ((status != WizardFalse) && (CompareStringInfo(target,filetype) != 0))
    status=WizardFalse;
  target=DestroyStringInfo(target);
  filetype=DestroyStringInfo(filetype);
  return(status != WizardFalse ? WizardTrue : WizardFalse);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   R e a d K e y r i n g R e c o r d                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ReadKeyringRecord() reads one keyring record, the record signature having
%  already been consumed.  On success the record owns its id, key, and nonce
%  (release them with ResetKeyringRecord).  On failure nothing is left allocated.
%
%  The format of the ReadKeyringRecord method is:
%
%      WizardBooleanType ReadKeyringRecord(FileInfo *file_info,
%        KeyringInfo *record)
%
%  A description of each parameter follows:
%
%    o file_info: The keyring file.
%
%    o record: Receives the protocol version, timestamp, id, key, and nonce.
%
*/
static WizardBooleanType ReadKeyringRecord(FileInfo *file_info,
  KeyringInfo *record)
{
  size_t
    length;

  WizardSizeType
    timestamp;

  WizardStatusType
    status;

  length=0;
  timestamp=0;
  status=ReadFile32Bits(file_info,&length);
  status&=ReadFile16Bits(file_info,&record->protocol_major);
  status&=ReadFile16Bits(file_info,&record->protocol_minor);
  if (status == WizardFalse)
    return(WizardFalse);
  if (record->protocol_major > KeyringProtocolMajorVersion)
    return(WizardFalse);
  if ((record->protocol_major == 1) && (record->protocol_minor == 0))
    timestamp=(WizardSizeType) length;
  else
    status&=ReadFile64Bits(file_info,&timestamp);
  if (status == WizardFalse)
    return(WizardFalse);
  record->timestamp=(time_t) timestamp;
  record->id=ReadKeyringField(file_info);
  if (record->id != (StringInfo *) NULL)
    record->key=ReadKeyringField(file_info);
  if (record->key != (StringInfo *) NULL)
    record->nonce=ReadKeyringField(file_info);
  if (record->nonce == (StringInfo *) NULL)
    {
      ResetKeyringRecord(record);
      return(WizardFalse);
    }
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e K e y r i n g I n f o                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireKeyringInfo() allocates the KeyringInfo structure.
%
%  The format of the AcquireKeyringInfo method is:
%
%      KeyringInfo *AcquireKeyringInfo(const char *path)
%
%  A description of each parameter follows:
%
%    o path: The keyring path.
%
*/
WizardExport KeyringInfo *AcquireKeyringInfo(const char *path)
{
  KeyringInfo
    *keyring_info;

  keyring_info=(KeyringInfo *) AcquireWizardMemory(sizeof(*keyring_info));
  if (keyring_info == (KeyringInfo *) NULL)
    ThrowWizardFatalError(KeyringDomain,MemoryError);
  (void) memset(keyring_info,0,sizeof(*keyring_info));
  keyring_info->path=(char *) NULL;
  if (path != (char *) NULL)
    keyring_info->path=ConstantString(path);
  keyring_info->id=(StringInfo *) NULL;
  keyring_info->key=(StringInfo *) NULL;
  keyring_info->nonce=(StringInfo *) NULL;
  keyring_info->protocol_major=KeyringProtocolMajorVersion;
  keyring_info->protocol_minor=KeyringProtocolMinorVersion;
  keyring_info->timestamp=time((time_t *) NULL);
  keyring_info->signature=WizardSignature;
  return(keyring_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y K e y r i n g I n f o                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyKeyringInfo() zeros memory associated with the KeyringInfo structure.
%
%  The format of the DestroyKeyringInfo method is:
%
%      KeyringInfo *DestroyKeyringInfo(KeyringInfo *keyring_info)
%
%  A description of each parameter follows:
%
%    o keyring_info: The ring info.
%
*/
WizardExport KeyringInfo *DestroyKeyringInfo(KeyringInfo *keyring_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  if (keyring_info->nonce != (StringInfo *) NULL)
    keyring_info->nonce=DestroyStringInfo(keyring_info->nonce);
  if (keyring_info->key != (StringInfo *) NULL)
    keyring_info->key=DestroyStringInfo(keyring_info->key);
  if (keyring_info->id != (StringInfo *) NULL)
    keyring_info->id=DestroyStringInfo(keyring_info->id);
  if (keyring_info->path != (char *) NULL)
    keyring_info->path=DestroyString(keyring_info->path);
  keyring_info->signature=(~WizardSignature);
  keyring_info=(KeyringInfo *) RelinquishWizardMemory(keyring_info);
  return(keyring_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   E x p o r t K e y r i n g K e y                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ExportKeyringKey() exports a key from the keyring.
%
%  The format of the ExportKeyringKey method is:
%
%      WizardBooleanType ExportKeyringKey(KeyringInfo *keyring_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o keyring_info: The ring info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/

static WizardBooleanType ThrowCorruptKeyring(const char *filename,
  const char *function,const size_t line,FileInfo *file_info,
  ExceptionInfo *exception)
{
  (void) ThrowWizardException(exception,filename,function,line,KeyringError,
    "corrupt key ring file `%s'",GetFilePath(file_info));
  (void) DestroyFileInfo(file_info,exception);
  return(WizardFalse);
}

WizardExport WizardBooleanType ExportKeyringKey(KeyringInfo *keyring_info,
  ExceptionInfo *exception)
{
  FileInfo
    *file_info;

  KeyringInfo
    record;

  size_t
    signature;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  WizardAssert(KeyringDomain,exception != (ExceptionInfo *) NULL);
  if (keyring_info->id == (StringInfo *) NULL)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to export key (the key id is not set)");
      return(WizardFalse);
    }
  file_info=AcquireFileInfo(keyring_info->path,KeyringFilename,ReadFileMode,
    exception);
  if (file_info == (FileInfo *) NULL)
    return(WizardFalse);
  if (ReadKeyringHeader(file_info) == WizardFalse)
    return(ThrowCorruptKeyring(GetWizardModule(),file_info,exception));
  (void) memset(&record,0,sizeof(record));
  signature=0;
  while (ReadFile32Bits(file_info,&signature) != 0)
  {
    if (signature != WizardSignature)
      return(ThrowCorruptKeyring(GetWizardModule(),file_info,exception));
    if (ReadKeyringRecord(file_info,&record) == WizardFalse)
      return(ThrowCorruptKeyring(GetWizardModule(),file_info,exception));
    if (CompareStringInfo(keyring_info->id,record.id) == 0)
      {
        if ((record.protocol_major < KeyringProtocolMajorVersion) ||
            ((record.protocol_major == KeyringProtocolMajorVersion) &&
             (record.protocol_minor < KeyringSupportedMinorVersion)))
          {
            char
              *id;

            /*
              Keys from keyring protocol 1.0 and 1.1 were wrapped with the raw
              passphrase; they belong to cipher protocol 1.0 content, which is
              no longer supported.
            */
            id=StringInfoToHexString(record.id);
            (void) ThrowWizardException(exception,GetWizardModule(),
              KeyringError,"key `%s' uses keyring protocol %u.%u, which is no "
              "longer supported: `%s'",id,(unsigned int) record.protocol_major,
              (unsigned int) record.protocol_minor,GetFilePath(file_info));
            id=DestroyString(id);
            ResetKeyringRecord(&record);
            file_info=DestroyFileInfo(file_info,exception);
            return(WizardFalse);
          }
        keyring_info->protocol_major=record.protocol_major;
        keyring_info->protocol_minor=record.protocol_minor;
        keyring_info->timestamp=record.timestamp;
        SetKeyringKey(keyring_info,record.key);
        SetKeyringNonce(keyring_info,record.nonce);
        ResetKeyringRecord(&record);
        file_info=DestroyFileInfo(file_info,exception);
        return(WizardTrue);
      }
    ResetKeyringRecord(&record);
  }
  file_info=DestroyFileInfo(file_info,exception);
  return(WizardFalse);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t K e y r i n g K e y                                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetKeyringKey() returns the keyring key.
%
%  The format of the GetKeyringKey method is:
%
%      const StringInfo *GetKeyringKey(const KeyringInfo *keyring_info)
%
%  A description of each parameter follows:
%
%    o keyring_info: The keyring info.
%
*/
WizardExport const StringInfo *GetKeyringKey(const KeyringInfo *keyring_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  return(keyring_info->key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t K e y r i n g N o n c e                                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetKeyringNonce() returns the keyring nonce.
%
%  The format of the GetKeyringNonce method is:
%
%      const StringInfo *GetKeyringNonce(const KeyringInfo *keyring_info)
%
%  A description of each parameter follows:
%
%    o keyring_info: The keyring info.
%
*/
WizardExport const StringInfo *GetKeyringNonce(const KeyringInfo *keyring_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  return(keyring_info->nonce);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   I m p o r t K e y r i n g K e y                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ImportKeyringKey() imports a key to the keyring.
%
%  The format of the ImportKeyringKey method is:
%
%      WizardBooleanType ImportKeyringKey(KeyringInfo *keyring_info,
%        ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o keyring_info: The ring info.
%
%    o exception: Return any errors or warnings in this structure.
%
*/

static WizardBooleanType IsKeyringIntact(const char *path,
  ExceptionInfo *exception)
{
  FileInfo
    *file_info;

  KeyringInfo
    record;

  size_t
    signature;

  WizardBooleanType
    status;

  WizardOffsetType
    extent,
    offset;

  /*
    Keys are appended to the keyring: refuse a file that is not a keyring (we
    would overwrite it) or one that is damaged (nothing could read the new
    key).  A missing or empty file is fine, it becomes a new keyring.
  */
  file_info=AcquireFileInfo(path,KeyringFilename,ReadFileMode,exception);
  if (file_info == (FileInfo *) NULL)
    return(WizardTrue);
  extent=(WizardOffsetType) GetFileProperties(file_info)->st_size;
  if (extent == 0)
    {
      file_info=DestroyFileInfo(file_info,exception);
      return(WizardTrue);
    }
  status=ReadKeyringHeader(file_info);
  (void) memset(&record,0,sizeof(record));
  while (status != WizardFalse)
  {
    offset=(WizardOffsetType) lseek(GetFileDescriptor(file_info),0,SEEK_CUR);
    if (offset == extent)
      break;
    signature=0;
    status=ReadFile32Bits(file_info,&signature);
    if ((status != WizardFalse) && (signature != WizardSignature))
      status=WizardFalse;
    if (status != WizardFalse)
      status=ReadKeyringRecord(file_info,&record);
    ResetKeyringRecord(&record);
  }
  if (status == WizardFalse)
    return(ThrowCorruptKeyring(GetWizardModule(),file_info,exception));
  file_info=DestroyFileInfo(file_info,exception);
  return(WizardTrue);
}

WizardExport WizardBooleanType ImportKeyringKey(KeyringInfo *keyring_info,
  ExceptionInfo *exception)
{
  FileInfo
    *file_info;

  KeyringInfo
    *import_info;

  WizardStatusType
    status;

  size_t
    length;

  StringInfo
    *filetype,
    *magick;

  WizardOffsetType
    offset;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  WizardAssert(KeyringDomain,exception != (ExceptionInfo *) NULL);
  if ((keyring_info->id == (StringInfo *) NULL) ||
      (keyring_info->key == (StringInfo *) NULL) ||
      (keyring_info->nonce == (StringInfo *) NULL) ||
      (GetStringInfoLength(keyring_info->id) > KeyringMaxFieldLength) ||
      (GetStringInfoLength(keyring_info->key) > KeyringMaxFieldLength) ||
      (GetStringInfoLength(keyring_info->nonce) > KeyringMaxFieldLength))
    {
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to import key (the id, key, and nonce must be set and no "
        "longer than %lu bytes)",(unsigned long) KeyringMaxFieldLength);
      return(WizardFalse);
    }
  if (IsKeyringIntact(keyring_info->path,exception) == WizardFalse)
    return(WizardFalse);
  import_info=AcquireKeyringInfo(keyring_info->path);
  SetKeyringId(import_info,keyring_info->id);
  if (ExportKeyringKey(import_info,exception) != WizardFalse)
    {
      char
        *id;

      /*
        Duplicate keys are not allowed in the keyring.
      */
      id=StringInfoToHexString(keyring_info->id);
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to import key `%s' (it is already in the keyring): %s",id,
        keyring_info->path != (char *) NULL ? keyring_info->path :
        KeyringFilename);
      id=DestroyString(id);
      import_info=DestroyKeyringInfo(import_info);
      return(WizardFalse);
    }
  import_info=DestroyKeyringInfo(import_info);
  file_info=AcquireFileInfo(keyring_info->path,KeyringFilename,WriteFileMode,
    exception);
  if (file_info == (FileInfo *) NULL)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to open or lock keyring `%s': %s",keyring_info->path !=
        (char *) NULL ? keyring_info->path : KeyringFilename,strerror(errno));
      return(WizardFalse);
    }
  magick=GetWizardMagick(WizardMagick,sizeof(WizardMagick));
  status=WriteFileChunk(file_info,GetStringInfoDatum(magick),
    GetStringInfoLength(magick));
  magick=DestroyStringInfo(magick);
  filetype=GetWizardMagick((unsigned char *) KeyringFiletype,
    strlen(KeyringFiletype));
  status&=WriteFileChunk(file_info,GetStringInfoDatum(filetype),
    GetStringInfoLength(filetype));
  filetype=DestroyStringInfo(filetype);
  offset=lseek(GetFileDescriptor(file_info),0,SEEK_END);
  if (offset == -1)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to seek keyring `%s': %s",GetFilePath(file_info),
        strerror(errno));
      file_info=DestroyFileInfo(file_info,exception);
      return(WizardFalse);
    }
  status&=WriteFile32Bits(file_info,keyring_info->signature);
  status&=WriteFile32Bits(file_info,0U);
  status&=WriteFile16Bits(file_info,keyring_info->protocol_major);
  status&=WriteFile16Bits(file_info,keyring_info->protocol_minor);
  status&=WriteFile64Bits(file_info,(WizardSizeType) keyring_info->timestamp);
  length=GetStringInfoLength(keyring_info->id);
  status&=WriteFile32Bits(file_info,(size_t) length);
  status&=WriteFileChunk(file_info,GetStringInfoDatum(keyring_info->id),length);
  length=GetStringInfoLength(keyring_info->key);
  status&=WriteFile32Bits(file_info,(size_t) length);
  status&=WriteFileChunk(file_info,GetStringInfoDatum(keyring_info->key),
    length);
  length=GetStringInfoLength(keyring_info->nonce);
  status&=WriteFile32Bits(file_info,(size_t) length);
  status&=WriteFileChunk(file_info,GetStringInfoDatum(keyring_info->nonce),
    length);
  if (status == WizardFalse)
    {
      (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
        "unable to write keyring `%s': %s",GetFilePath(file_info),
        strerror(errno));
      /*
        Remove the partial record so the existing keys remain usable.
      */
      if (ftruncate(GetFileDescriptor(file_info),(off_t) offset) != 0)
        (void) ThrowWizardException(exception,GetWizardModule(),KeyringError,
          "unable to restore keyring `%s': %s",GetFilePath(file_info),
          strerror(errno));
      file_info=DestroyFileInfo(file_info,exception);
      return(WizardFalse);
    }
  file_info=DestroyFileInfo(file_info,exception);
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   P r i n t K e y r i n g P r o p e r t i e s                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  PrintKeyringProperties() prints properties associated with each key in the
%  keyring.
%
%  The format of the PrintKeyringProperties method is:
%
%      WizardBooleanType PrintKeyringProperties(const char *path,
%        BlobInfo *keyring_blob,ExceptionInfo *exception)
%
%  A description of each parameter follows:
%
%    o path: the keyring path.
%
%    o keyring_blob: list the key properties to this blob.
%
%    o exception: Return any errors or warnings in this structure.
%
*/
WizardExport WizardBooleanType PrintKeyringProperties(const char *path,
  BlobInfo *keyring_blob,ExceptionInfo *exception)
{
  char
    *canonical_path,
    *hex,
    *keyring_rdf,
    message[WizardPathExtent];

  const struct stat
    *properties;

  FileInfo
    *file_info;

  KeyringInfo
    keyring_info;

  ssize_t
    count;

  size_t
    length,
    signature;

  WizardStatusType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(KeyringDomain,keyring_blob != (BlobInfo *) NULL);
  WizardAssert(KeyringDomain,exception != (ExceptionInfo *) NULL);
  file_info=AcquireFileInfo(path,KeyringFilename,ReadFileMode,exception);
  if (file_info == (FileInfo *) NULL)
    return(WizardTrue);
  keyring_rdf=AcquireString("  <keyring:Keyring rdf:about=\"");
  canonical_path=CanonicalXMLContent(GetFilePath(file_info),WizardFalse);
  (void) ConcatenateString(&keyring_rdf,canonical_path);
  (void) ConcatenateString(&keyring_rdf,"\">\n");
  properties=GetFileProperties(file_info);
  (void) ConcatenateString(&keyring_rdf,"    <keyring:modify-date>");
  (void) FormatWizardTime(properties->st_mtime,WizardPathExtent,message);
  (void) ConcatenateString(&keyring_rdf,message);
  (void) ConcatenateString(&keyring_rdf,"</keyring:modify-date>\n");
  (void) ConcatenateString(&keyring_rdf,"    <keyring:create-date>");
  (void) FormatWizardTime(properties->st_ctime,WizardPathExtent,message);
  (void) ConcatenateString(&keyring_rdf,message);
  (void) ConcatenateString(&keyring_rdf,"</keyring:create-date>\n");
  (void) ConcatenateString(&keyring_rdf,"    <keyring:timestamp>");
  (void) FormatWizardTime(time((time_t *) NULL),WizardPathExtent,message);
  (void) ConcatenateString(&keyring_rdf,message);
  (void) ConcatenateString(&keyring_rdf,"</keyring:timestamp>\n");
  (void) ConcatenateString(&keyring_rdf,"  </keyring:Keyring>\n");
  length=strlen(keyring_rdf);
  count=WriteBlob(keyring_blob,length,(unsigned char *) keyring_rdf);
  keyring_rdf=DestroyString(keyring_rdf);
  if (count != (ssize_t) length)
    {
      ThrowFileException(exception,FileError,GetFilePath(file_info));
      canonical_path=DestroyString(canonical_path);
      file_info=DestroyFileInfo(file_info,exception);
      return(WizardFalse);
    }
  status=ReadKeyringHeader(file_info);
  (void) memset(&keyring_info,0,sizeof(keyring_info));
  signature=0;
  while ((status != WizardFalse) &&
         (ReadFile32Bits(file_info,&signature) != 0))
  {
    if (signature != WizardSignature)
      {
        status=WizardFalse;
        break;
      }
    if (ReadKeyringRecord(file_info,&keyring_info) == WizardFalse)
      {
        status=WizardFalse;
        break;
      }
    keyring_rdf=AcquireString("  <keyring:Key rdf:about=\"");
    hex=StringInfoToHexString(keyring_info.id);
    (void) ConcatenateString(&keyring_rdf,hex);
    hex=DestroyString(hex);
    (void) ConcatenateString(&keyring_rdf,"\">\n");
    (void) ConcatenateString(&keyring_rdf,"    <keyring:memberOf "
      "rdf:resource=\"");
    (void) ConcatenateString(&keyring_rdf,canonical_path);
    (void) ConcatenateString(&keyring_rdf,"\"/>\n");
    (void) ConcatenateString(&keyring_rdf,"    <keyring:nonce>");
    hex=StringInfoToHexString(keyring_info.nonce);
    (void) ConcatenateString(&keyring_rdf,hex);
    hex=DestroyString(hex);
    (void) ConcatenateString(&keyring_rdf,"</keyring:nonce>\n");
    (void) ConcatenateString(&keyring_rdf,"    <keyring:timestamp>");
    (void) FormatWizardTime(keyring_info.timestamp,WizardPathExtent,message);
    (void) ConcatenateString(&keyring_rdf,message);
    (void) ConcatenateString(&keyring_rdf,"</keyring:timestamp>\n");
    (void) ConcatenateString(&keyring_rdf,"    <keyring:protocol>");
    (void) FormatLocaleString(message,WizardPathExtent,"%u.%u",
      (unsigned int) keyring_info.protocol_major,
      (unsigned int) keyring_info.protocol_minor);
    (void) ConcatenateString(&keyring_rdf,message);
    (void) ConcatenateString(&keyring_rdf,"</keyring:protocol>\n");
    (void) ConcatenateString(&keyring_rdf,"  </keyring:Key>\n");
    ResetKeyringRecord(&keyring_info);
    length=strlen(keyring_rdf);
    count=WriteBlob(keyring_blob,length,(unsigned char *) keyring_rdf);
    keyring_rdf=DestroyString(keyring_rdf);
    if (count != (ssize_t) length)
      {
        ThrowFileException(exception,FileError,GetFilePath(file_info));
        canonical_path=DestroyString(canonical_path);
        file_info=DestroyFileInfo(file_info,exception);
        return(WizardFalse);
      }
  }
  canonical_path=DestroyString(canonical_path);
  if (status == WizardFalse)
    return(ThrowCorruptKeyring(GetWizardModule(),file_info,exception));
  file_info=DestroyFileInfo(file_info,exception);
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t K e y r i n g I d                                                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetKeyringId() sets the keyring id.
%
%  The format of the SetKeyringId method is:
%
%      void SetKeyringId(KeyringInfo *keyring_info,const StringInfo *id)
%
%  A description of each parameter follows:
%
%    o keyring_info: The keyring info.
%
%    o id: The id.
%
*/
WizardExport void SetKeyringId(KeyringInfo *keyring_info,const StringInfo *id)
{
  StringInfo
    *clone;

  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  clone=CloneStringInfo(id);
  if (keyring_info->id != (StringInfo *) NULL)
    keyring_info->id=DestroyStringInfo(keyring_info->id);
  keyring_info->id=clone;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t K e y r i n g K e y                                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetKeyringKey() sets the keyring key.
%
%  The format of the SetKeyringKey method is:
%
%      void SetKeyringKey(KeyringInfo *keyring_info,const StringInfo *key)
%
%  A description of each parameter follows:
%
%    o keyring_info: The keyring info.
%
%    o key: The key.
%
*/
WizardExport void SetKeyringKey(KeyringInfo *keyring_info,const StringInfo *key)
{
  StringInfo
    *clone;

  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  clone=CloneStringInfo(key);
  if (keyring_info->key != (StringInfo *) NULL)
    keyring_info->key=DestroyStringInfo(keyring_info->key);
  keyring_info->key=clone;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t K e y r i n g N o n c e                                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetKeyringNonce() sets the keyring nonce.
%
%  The format of the SetKeyringNonce method is:
%
%      void SetKeyringNonce(KeyringInfo *keyring_info,const StringInfo *nonce)
%
%  A description of each parameter follows:
%
%    o keyring_info: The keyring info.
%
%    o nonce: The nonce.
%
*/
WizardExport void SetKeyringNonce(KeyringInfo *keyring_info,
  const StringInfo *nonce)
{
  StringInfo
    *clone;

  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  clone=CloneStringInfo(nonce);
  if (keyring_info->nonce != (StringInfo *) NULL)
    keyring_info->nonce=DestroyStringInfo(keyring_info->nonce);
  keyring_info->nonce=clone;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t K e y r i n g P a t h                                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetKeyringPath() sets the keyring path.
%
%  The format of the SetKeyringPath method is:
%
%      void SetKeyringPath(KeyringInfo *keyring_info,const char *path)
%
%  A description of each parameter follows:
%
%    o keyring_info: The keyring info.
%
%    o path: The keyring path.
%
*/
WizardExport void SetKeyringPath(KeyringInfo *keyring_info,const char *path)
{
  WizardAssert(KeyringDomain,keyring_info != (KeyringInfo *) NULL);
  WizardAssert(KeyringDomain,keyring_info->signature == WizardSignature);
  (void) CloneString(&keyring_info->path,path);
}
