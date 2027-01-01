/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%                    M   M  L      K   K  EEEEE  M   M                        %
%                    MM MM  L      K  K   E      MM MM                        %
%                    M M M  L      KKK    EEE    M M M                        %
%                    M   M  L      K  K   E      M   M                        %
%                    M   M  LLLLL  K   K  EEEEE  M   M                        %
%                                                                             %
%                                                                             %
%           Wizard's Toolkit ML-KEM-1024 Key Encapsulation Methods            %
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
%  ML-KEM is the module-lattice-based key-encapsulation mechanism standardized
%  by NIST in FIPS 203 (August 2024).  It is believed to be secure against an
%  adversary equipped with a large-scale quantum computer.  This module
%  implements the ML-KEM-1024 parameter set (NIST security category 5):
%
%    n = 256, q = 3329, k = 4, eta1 = 2, eta2 = 2, du = 11, dv = 5
%
%  A public (encapsulation) key is 1568 bytes, a private (decapsulation) key
%  is 3168 bytes, a ciphertext is 1568 bytes, and the shared secret is 32
%  bytes.  The SHA3-256, SHA3-512, SHAKE128, and SHAKE256 functions that
%  ML-KEM requires are provided by a self-contained Keccak sponge.
%
%  Coefficient arithmetic avoids secret-dependent branches, table lookups,
%  and hardware division, and decapsulation uses implicit rejection with a
%  constant-time ciphertext comparison as FIPS 203 requires.
%
*/

/*
  Include declarations.
*/
#include "wizard/studio.h"
#include "wizard/exception.h"
#include "wizard/exception-private.h"
#include "wizard/memory_.h"
#include "wizard/mlkem.h"
#include "wizard/random_.h"

/*
  Define declarations.
*/
#define MLKEMBarrett  1290167U  /* floor(2^32/q) */
#define MLKEMDu  11
#define MLKEMDv  5
#define MLKEMK  4
#define MLKEMN  256
#define MLKEMPolynomialBytes  384
#define MLKEMPRFLength  128  /* 64*eta for eta = 2 */
#define MLKEMQ  3329U
#define MLKEMRandomHash  SHA2256Hash
#define SHA3256Rate  136
#define SHA3512Rate  72
#define SHAKE128Rate  168
#define SHAKE256Rate  136

/*
  Typedef declarations.
*/
typedef struct _KeccakInfo
{
  WizardSizeType
    state[25];

  size_t
    rate,
    offset;
} KeccakInfo;

typedef struct _MLKEMPolynomial
{
  unsigned short
    coefficients[MLKEMN];
} MLKEMPolynomial;

struct _MLKEMInfo
{
  StringInfo
    *ciphertext,
    *id,
    *private_key,
    *public_key,
    *shared_secret;

  RandomInfo
    *random_info;

  time_t
    timestamp;

  size_t
    signature;
};

/*
  Static declarations.
*/
static const WizardSizeType
  KeccakRoundConstants[24] =
  {
    WizardULLConstant(0x0000000000000001),
    WizardULLConstant(0x0000000000008082),
    WizardULLConstant(0x800000000000808A),
    WizardULLConstant(0x8000000080008000),
    WizardULLConstant(0x000000000000808B),
    WizardULLConstant(0x0000000080000001),
    WizardULLConstant(0x8000000080008081),
    WizardULLConstant(0x8000000000008009),
    WizardULLConstant(0x000000000000008A),
    WizardULLConstant(0x0000000000000088),
    WizardULLConstant(0x0000000080008009),
    WizardULLConstant(0x000000008000000A),
    WizardULLConstant(0x000000008000808B),
    WizardULLConstant(0x800000000000008B),
    WizardULLConstant(0x8000000000008089),
    WizardULLConstant(0x8000000000008003),
    WizardULLConstant(0x8000000000008002),
    WizardULLConstant(0x8000000000000080),
    WizardULLConstant(0x000000000000800A),
    WizardULLConstant(0x800000008000000A),
    WizardULLConstant(0x8000000080008081),
    WizardULLConstant(0x8000000000008080),
    WizardULLConstant(0x0000000080000001),
    WizardULLConstant(0x8000000080008008)
  };

static const unsigned int
  KeccakPi[24] =
  {
    10,  7, 11, 17, 18,  3,  5, 16,  8, 21, 24,  4,
    15, 23, 19, 13, 12,  2, 20, 14, 22,  9,  6,  1
  },
  KeccakRho[24] =
  {
     1,  3,  6, 10, 15, 21, 28, 36, 45, 55,  2, 14,
    27, 41, 56,  8, 25, 43, 62, 18, 39, 61, 20, 44
  };

/*
  Zetas[i] = 17^BitRev7(i) mod q; Gammas[i] = 17^(2*BitRev7(i)+1) mod q.
*/
static const unsigned short
  Zetas[128] =
  {
       1, 1729, 2580, 3289, 2642,  630, 1897,  848,
    1062, 1919,  193,  797, 2786, 3260,  569, 1746,
     296, 2447, 1339, 1476, 3046,   56, 2240, 1333,
    1426, 2094,  535, 2882, 2393, 2879, 1974,  821,
     289,  331, 3253, 1756, 1197, 2304, 2277, 2055,
     650, 1977, 2513,  632, 2865,   33, 1320, 1915,
    2319, 1435,  807,  452, 1438, 2868, 1534, 2402,
    2647, 2617, 1481,  648, 2474, 3110, 1227,  910,
      17, 2761,  583, 2649, 1637,  723, 2288, 1100,
    1409, 2662, 3281,  233,  756, 2156, 3015, 3050,
    1703, 1651, 2789, 1789, 1847,  952, 1461, 2687,
     939, 2308, 2437, 2388,  733, 2337,  268,  641,
    1584, 2298, 2037, 3220,  375, 2549, 2090, 1645,
    1063,  319, 2773,  757, 2099,  561, 2466, 2594,
    2804, 1092,  403, 1026, 1143, 2150, 2775,  886,
    1722, 1212, 1874, 1029, 2110, 2935,  885, 2154
  },
  Gammas[128] =
  {
      17, 3312, 2761,  568,  583, 2746, 2649,  680,
    1637, 1692,  723, 2606, 2288, 1041, 1100, 2229,
    1409, 1920, 2662,  667, 3281,   48,  233, 3096,
     756, 2573, 2156, 1173, 3015,  314, 3050,  279,
    1703, 1626, 1651, 1678, 2789,  540, 1789, 1540,
    1847, 1482,  952, 2377, 1461, 1868, 2687,  642,
     939, 2390, 2308, 1021, 2437,  892, 2388,  941,
     733, 2596, 2337,  992,  268, 3061,  641, 2688,
    1584, 1745, 2298, 1031, 2037, 1292, 3220,  109,
     375, 2954, 2549,  780, 2090, 1239, 1645, 1684,
    1063, 2266,  319, 3010, 2773,  556,  757, 2572,
    2099, 1230,  561, 2768, 2466,  863, 2594,  735,
    2804,  525, 1092, 2237,  403, 2926, 1026, 2303,
    1143, 2186, 2150, 1179, 2775,  554,  886, 2443,
    1722, 1607, 1212, 2117, 1874, 1455, 1029, 2300,
    2110, 1219, 2935,  394,  885, 2444, 2154, 1175
  };

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e M L K E M I n f o                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireMLKEMInfo() allocates the MLKEMInfo structure.
%
%  The format of the AcquireMLKEMInfo method is:
%
%      MLKEMInfo *AcquireMLKEMInfo(void)
%
*/
WizardExport MLKEMInfo *AcquireMLKEMInfo(void)
{
  MLKEMInfo
    *mlkem_info;

  mlkem_info=(MLKEMInfo *) AcquireWizardMemory(sizeof(*mlkem_info));
  if (mlkem_info == (MLKEMInfo *) NULL)
    ThrowWizardFatalError(AuthenticateDomain,MemoryError);
  (void) memset(mlkem_info,0,sizeof(*mlkem_info));
  mlkem_info->timestamp=time((time_t *) NULL);
  mlkem_info->signature=WizardSignature;
  return(mlkem_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e c a p s u l a t e M L K E M                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DecapsulateMLKEM() recovers the shared secret from a ciphertext with the
%  private (decapsulation) key (FIPS 203 algorithms 18 and 21).  It returns
%  WizardFalse if the private key or ciphertext is malformed, including a
%  private key whose embedded public key hash does not match, which is what a
%  private key unwrapped with the wrong passphrase looks like.  A well-formed
%  but forged or corrupted ciphertext does not fail: per FIPS 203 it yields a
%  pseudorandom shared secret (implicit rejection).  On success the key id is
%  set to the hash of the public key embedded in the private key.
%
%  The format of the DecapsulateMLKEM method is:
%
%      WizardBooleanType DecapsulateMLKEM(MLKEMInfo *mlkem_info,
%        const StringInfo *private_key,const StringInfo *ciphertext)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
%    o private_key: The 3168-byte private key.
%
%    o ciphertext: The 1568-byte ciphertext.
%
*/

static void SecureWipe(void *memory,const size_t length)
{
  volatile unsigned char
    *p;

  size_t
    i;

  /*
    SecureWipe() zeros memory in a way the compiler cannot optimize away as a dead store.
  */
  p=(volatile unsigned char *) memory;
  for (i=0; i < length; i++)
    p[i]=0;
}

static StringInfo *DestroySecretString(StringInfo *string_info)
{
  SecureWipe(GetStringInfoDatum(string_info),GetStringInfoLength(string_info));
  return(DestroyStringInfo(string_info));
}

static inline WizardSizeType RotateKeccakLane(const WizardSizeType lane,const unsigned int count)
{
  /*
    Keccak-f[1600] sponge: SHA3-256, SHA3-512, SHAKE128, and SHAKE256.
  */
  return((lane << count) | (lane >> (64-count)));
}

static void KeccakPermutation(WizardSizeType *state)
{
  ssize_t
    i,
    round,
    x,
    y;

  WizardSizeType
    C[5],
    D,
    lane,
    swap;

  for (round=0; round < 24; round++)
  {
    /*
      Theta.
    */
    for (x=0; x < 5; x++)
      C[x]=state[x] ^ state[x+5] ^ state[x+10] ^ state[x+15] ^ state[x+20];
    for (x=0; x < 5; x++)
    {
      D=C[(x+4) % 5] ^ RotateKeccakLane(C[(x+1) % 5],1);
      for (y=0; y < 25; y+=5)
        state[y+x]^=D;
    }
    /*
      Rho and pi.
    */
    lane=state[1];
    for (i=0; i < 24; i++)
    {
      swap=state[KeccakPi[i]];
      state[KeccakPi[i]]=RotateKeccakLane(lane,KeccakRho[i]);
      lane=swap;
    }
    /*
      Chi.
    */
    for (y=0; y < 25; y+=5)
    {
      for (x=0; x < 5; x++)
        C[x]=state[y+x];
      for (x=0; x < 5; x++)
        state[y+x]=C[x] ^ ((~C[(x+1) % 5]) & C[(x+2) % 5]);
    }
    /*
      Iota.
    */
    state[0]^=KeccakRoundConstants[round];
  }
  SecureWipe(C,sizeof(C));
  SecureWipe(&D,sizeof(D));
  SecureWipe(&lane,sizeof(lane));
  SecureWipe(&swap,sizeof(swap));
}

static void InitializeKeccak(KeccakInfo *keccak_info,const size_t rate)
{
  (void) memset(keccak_info,0,sizeof(*keccak_info));
  keccak_info->rate=rate;
}

static void AbsorbKeccak(KeccakInfo *keccak_info,const unsigned char *message,const size_t length)
{
  size_t
    i;

  for (i=0; i < length; i++)
  {
    keccak_info->state[keccak_info->offset >> 3]^=(WizardSizeType) message[i] <<
      (8*(keccak_info->offset & 0x07));
    keccak_info->offset++;
    if (keccak_info->offset == keccak_info->rate)
      {
        KeccakPermutation(keccak_info->state);
        keccak_info->offset=0;
      }
  }
}

static void FinalizeKeccak(KeccakInfo *keccak_info,const unsigned char pad)
{
  keccak_info->state[keccak_info->offset >> 3]^=(WizardSizeType) pad <<
    (8*(keccak_info->offset & 0x07));
  keccak_info->state[(keccak_info->rate-1) >> 3]^=(WizardSizeType) 0x80 <<
    (8*((keccak_info->rate-1) & 0x07));
  KeccakPermutation(keccak_info->state);
  keccak_info->offset=0;
}

static void SqueezeKeccak(KeccakInfo *keccak_info,unsigned char *digest,const size_t length)
{
  size_t
    i;

  for (i=0; i < length; i++)
  {
    if (keccak_info->offset == keccak_info->rate)
      {
        KeccakPermutation(keccak_info->state);
        keccak_info->offset=0;
      }
    digest[i]=(unsigned char) (keccak_info->state[keccak_info->offset >> 3] >>
      (8*(keccak_info->offset & 0x07)));
    keccak_info->offset++;
  }
}

static void HashKeccak(const size_t rate,const unsigned char pad,
  const unsigned char *alpha,const size_t alpha_length,
  const unsigned char *beta,const size_t beta_length,unsigned char *digest,const size_t length)
{
  KeccakInfo
    keccak_info;

  InitializeKeccak(&keccak_info,rate);
  AbsorbKeccak(&keccak_info,alpha,alpha_length);
  if (beta != (const unsigned char *) NULL)
    AbsorbKeccak(&keccak_info,beta,beta_length);
  FinalizeKeccak(&keccak_info,pad);
  SqueezeKeccak(&keccak_info,digest,length);
  SecureWipe(&keccak_info,sizeof(keccak_info));
}

static inline unsigned short ReduceMLKEM(const unsigned int x)
{
  unsigned int
    r,
    t;

  /*
    Modular arithmetic in Z_q without branches or hardware division.
    Barrett reduction: valid for any x < 2^32 / 1353 (about 3.1 million q).
  */
  t=(unsigned int) (((WizardSizeType) x*MLKEMBarrett) >> 32);
  r=x-t*MLKEMQ;
  r-=MLKEMQ;
  r+=MLKEMQ & (0U-(r >> 31));
  return((unsigned short) r);
}

static inline unsigned int DivideMLKEM(const unsigned int x)
{
  unsigned int
    r,
    t;

  /*
    Return floor(x/q) for x < 2^31.
  */
  t=(unsigned int) (((WizardSizeType) x*MLKEMBarrett) >> 32);
  r=x-t*MLKEMQ;
  t+=1U ^ ((r-MLKEMQ) >> 31);
  return(t);
}

static inline unsigned short AddMLKEM(const unsigned short a,const unsigned short b)
{
  return(ReduceMLKEM((unsigned int) a+b));
}

static inline unsigned short SubtractMLKEM(const unsigned short a,const unsigned short b)
{
  return(ReduceMLKEM((unsigned int) a+MLKEMQ-b));
}

static inline unsigned short MultiplyMLKEM(const unsigned short a,const unsigned short b)
{
  return(ReduceMLKEM((unsigned int) a*b));
}

static inline unsigned short CompressMLKEM(const unsigned short x,const unsigned int d)
{
  /*
    Compress_d(x) = round((2^d/q)*x) mod 2^d.
  */
  return((unsigned short) (DivideMLKEM(((unsigned int) x << d)+(MLKEMQ >> 1)) & ((1U << d)-1)));
}

static inline unsigned short DecompressMLKEM(const unsigned short y,const unsigned int d)
{
  /*
    Decompress_d(y) = round((q/2^d)*y).
  */
  return((unsigned short) (((unsigned int) y*MLKEMQ+(1U << (d-1))) >> d));
}

/*
  Number-theoretic transform (FIPS 203 algorithms 9, 10, 11, and 12).
*/
static void ForwardNTT(MLKEMPolynomial *f)
{
  size_t
    i,
    j,
    length,
    start;

  unsigned short
    t,
    zeta;

  i=1;
  for (length=128; length >= 2; length>>=1)
    for (start=0; start < MLKEMN; start+=2*length)
    {
      zeta=Zetas[i++];
      for (j=start; j < (start+length); j++)
      {
        t=MultiplyMLKEM(zeta,f->coefficients[j+length]);
        f->coefficients[j+length]=SubtractMLKEM(f->coefficients[j],t);
        f->coefficients[j]=AddMLKEM(f->coefficients[j],t);
      }
    }
}

static void InverseNTT(MLKEMPolynomial *f)
{
  size_t
    i,
    j,
    length,
    start;

  unsigned short
    t,
    zeta;

  i=127;
  for (length=2; length <= 128; length<<=1)
    for (start=0; start < MLKEMN; start+=2*length)
    {
      zeta=Zetas[i--];
      for (j=start; j < (start+length); j++)
      {
        t=f->coefficients[j];
        f->coefficients[j]=AddMLKEM(t,f->coefficients[j+length]);
        f->coefficients[j+length]=MultiplyMLKEM(zeta,SubtractMLKEM(f->coefficients[j+length],t));
      }
    }
  for (j=0; j < MLKEMN; j++)
    f->coefficients[j]=MultiplyMLKEM(f->coefficients[j],3303);  /* 128^-1 */
}

static void MultiplyAccumulateNTT(MLKEMPolynomial *h,const MLKEMPolynomial *f,
  const MLKEMPolynomial *g)
{
  size_t
    i;

  unsigned short
    a0,
    a1,
    b0,
    b1;

  /*
    h += f*g in the NTT domain (BaseCaseMultiply for each degree-one pair).
  */
  for (i=0; i < (MLKEMN/2); i++)
  {
    a0=f->coefficients[2*i];
    a1=f->coefficients[2*i+1];
    b0=g->coefficients[2*i];
    b1=g->coefficients[2*i+1];
    h->coefficients[2*i]=AddMLKEM(h->coefficients[2*i],ReduceMLKEM(
      (unsigned int) a0*b0+MultiplyMLKEM(MultiplyMLKEM(a1,b1),Gammas[i])));
    h->coefficients[2*i+1]=AddMLKEM(h->coefficients[2*i+1],ReduceMLKEM(
      (unsigned int) a0*b1+(unsigned int) a1*b0));
  }
}

/*
  ByteEncode_d and ByteDecode_d (FIPS 203 algorithms 5 and 6).
*/
static void EncodeMLKEMPolynomial(const MLKEMPolynomial *f,const unsigned int d,
  unsigned char *bytes)
{
  size_t
    i;

  unsigned int
    accumulator,
    bits;

  accumulator=0;
  bits=0;
  for (i=0; i < MLKEMN; i++)
  {
    accumulator|=(unsigned int) f->coefficients[i] << bits;
    bits+=d;
    while (bits >= 8)
    {
      *bytes++=(unsigned char) (accumulator & 0xff);
      accumulator>>=8;
      bits-=8;
    }
  }
}

static void DecodeMLKEMPolynomial(const unsigned char *bytes,
  const unsigned int d,MLKEMPolynomial *f)
{
  size_t
    i;

  unsigned int
    accumulator,
    bits;

  accumulator=0;
  bits=0;
  for (i=0; i < MLKEMN; i++)
  {
    while (bits < d)
    {
      accumulator|=(unsigned int) (*bytes++) << bits;
      bits+=8;
    }
    f->coefficients[i]=(unsigned short) (accumulator & ((1U << d)-1));
    accumulator>>=d;
    bits-=d;
  }
}

static void DecodeMLKEMVector(const unsigned char *bytes,MLKEMPolynomial *v)
{
  size_t
    i,
    j;

  /*
    ByteDecode_12 reduces each coefficient modulo q.
  */
  for (i=0; i < MLKEMK; i++)
  {
    DecodeMLKEMPolynomial(bytes+i*MLKEMPolynomialBytes,12,v+i);
    for (j=0; j < MLKEMN; j++)
      v[i].coefficients[j]=ReduceMLKEM(v[i].coefficients[j]);
  }
}

/*
  K-PKE.Decrypt (FIPS 203 algorithm 15).
*/
static void DecryptPKE(const unsigned char *private_key,
  const unsigned char *ciphertext,unsigned char *m)
{
  MLKEMPolynomial
    s[MLKEMK],
    u,
    v,
    w;

  size_t
    i,
    j;

  DecodeMLKEMVector(private_key,s);
  (void) memset(&w,0,sizeof(w));
  for (i=0; i < MLKEMK; i++)
  {
    DecodeMLKEMPolynomial(ciphertext+i*32*MLKEMDu,MLKEMDu,&u);
    for (j=0; j < MLKEMN; j++)
      u.coefficients[j]=DecompressMLKEM(u.coefficients[j],MLKEMDu);
    ForwardNTT(&u);
    MultiplyAccumulateNTT(&w,s+i,&u);
  }
  InverseNTT(&w);
  DecodeMLKEMPolynomial(ciphertext+MLKEMK*32*MLKEMDu,MLKEMDv,&v);
  for (j=0; j < MLKEMN; j++)
    w.coefficients[j]=CompressMLKEM(SubtractMLKEM(DecompressMLKEM(
      v.coefficients[j],MLKEMDv),w.coefficients[j]),1);
  EncodeMLKEMPolynomial(&w,1,m);
  SecureWipe(s,sizeof(s));
  SecureWipe(&u,sizeof(u));
  SecureWipe(&v,sizeof(v));
  SecureWipe(&w,sizeof(w));
}

static void SampleMLKEMMatrix(const unsigned char *rho,const size_t row,
  const size_t column,MLKEMPolynomial *a)
{
  KeccakInfo
    keccak_info;

  size_t
    j;

  unsigned char
    bytes[3],
    indexes[2];

  unsigned int
    d1,
    d2;

  /*
    Sampling (FIPS 203 algorithms 7 and 8):
      A_hat[row][column] = SampleNTT(rho || column || row).
  */
  indexes[0]=(unsigned char) column;
  indexes[1]=(unsigned char) row;
  InitializeKeccak(&keccak_info,SHAKE128Rate);
  AbsorbKeccak(&keccak_info,rho,32);
  AbsorbKeccak(&keccak_info,indexes,2);
  FinalizeKeccak(&keccak_info,0x1F);
  j=0;
  while (j < MLKEMN)
  {
    SqueezeKeccak(&keccak_info,bytes,3);
    d1=(unsigned int) bytes[0] | (((unsigned int) bytes[1] & 0x0f) << 8);
    d2=((unsigned int) bytes[1] >> 4) | ((unsigned int) bytes[2] << 4);
    if (d1 < MLKEMQ)
      a->coefficients[j++]=(unsigned short) d1;
    if ((d2 < MLKEMQ) && (j < MLKEMN))
      a->coefficients[j++]=(unsigned short) d2;
  }
}

static void SampleMLKEMNoise(const unsigned char *seed,const unsigned char nonce,MLKEMPolynomial *f)
{
#define HashPRF(seed,nonce,digest) \
  HashKeccak(SHAKE256Rate,0x1F,seed,32,nonce,1,digest,MLKEMPRFLength)

  size_t
    i;

  unsigned char
    bytes[MLKEMPRFLength];

  unsigned int
    x,
    y;

  /*
    SamplePolyCBD_2(PRF_2(seed,nonce)): each byte yields two coefficients.
  */
  HashPRF(seed,&nonce,bytes);
  for (i=0; i < MLKEMPRFLength; i++)
  {
    x=(bytes[i] & 0x01)+((bytes[i] >> 1) & 0x01);
    y=((bytes[i] >> 2) & 0x01)+((bytes[i] >> 3) & 0x01);
    f->coefficients[2*i]=ReduceMLKEM(x+MLKEMQ-y);
    x=((bytes[i] >> 4) & 0x01)+((bytes[i] >> 5) & 0x01);
    y=((bytes[i] >> 6) & 0x01)+((bytes[i] >> 7) & 0x01);
    f->coefficients[2*i+1]=ReduceMLKEM(x+MLKEMQ-y);
  }
  SecureWipe(bytes,sizeof(bytes));
  SecureWipe(&x,sizeof(x));
  SecureWipe(&y,sizeof(y));
}

static void EncryptPKE(const unsigned char *public_key,const unsigned char *m,
  const unsigned char *r,unsigned char *ciphertext)
{
  MLKEMPolynomial
    a,
    e,
    mu,
    t[MLKEMK],
    u,
    v,
    y[MLKEMK];

  const unsigned char
    *rho;

  size_t
    i,
    j;

  unsigned char
    nonce;

  /*
    K-PKE.Encrypt (FIPS 203 algorithm 14).
  */
  DecodeMLKEMVector(public_key,t);
  rho=public_key+MLKEMK*MLKEMPolynomialBytes;
  nonce=0;
  for (i=0; i < MLKEMK; i++)
  {
    SampleMLKEMNoise(r,nonce++,y+i);
    ForwardNTT(y+i);
  }
  /*
    u = InverseNTT(A_hat^T * y_hat) + e1.
  */
  for (i=0; i < MLKEMK; i++)
  {
    (void) memset(&u,0,sizeof(u));
    for (j=0; j < MLKEMK; j++)
    {
      SampleMLKEMMatrix(rho,j,i,&a);
      MultiplyAccumulateNTT(&u,&a,y+j);
    }
    InverseNTT(&u);
    SampleMLKEMNoise(r,nonce++,&e);
    for (j=0; j < MLKEMN; j++)
      u.coefficients[j]=CompressMLKEM(AddMLKEM(u.coefficients[j],e.coefficients[j]),MLKEMDu);
    EncodeMLKEMPolynomial(&u,MLKEMDu,ciphertext+i*32*MLKEMDu);
  }
  /*
    v = InverseNTT(t_hat^T * y_hat) + e2 + Decompress_1(m).
  */
  (void) memset(&v,0,sizeof(v));
  for (i=0; i < MLKEMK; i++)
    MultiplyAccumulateNTT(&v,t+i,y+i);
  InverseNTT(&v);
  SampleMLKEMNoise(r,nonce++,&e);
  DecodeMLKEMPolynomial(m,1,&mu);
  for (j=0; j < MLKEMN; j++)
  {
    mu.coefficients[j]=DecompressMLKEM(mu.coefficients[j],1);
    v.coefficients[j]=CompressMLKEM(AddMLKEM(AddMLKEM(v.coefficients[j],
      e.coefficients[j]),mu.coefficients[j]),MLKEMDv);
  }
  EncodeMLKEMPolynomial(&v,MLKEMDv,ciphertext+MLKEMK*32*MLKEMDu);
  SecureWipe(y,sizeof(y));
  SecureWipe(&e,sizeof(e));
  SecureWipe(&mu,sizeof(mu));
  SecureWipe(&u,sizeof(u));
  SecureWipe(&v,sizeof(v));
}

static StringInfo *SetMLKEMString(StringInfo *string_info,
  const unsigned char *datum,const size_t length)
{
  /*
    Replace a StringInfo member with a copy of the given bytes.
  */
  if (string_info != (StringInfo *) NULL)
    string_info=DestroySecretString(string_info);
  string_info=AcquireStringInfo(length);
  SetStringInfoDatum(string_info,datum);
  return(string_info);
}

WizardExport WizardBooleanType DecapsulateMLKEM(MLKEMInfo *mlkem_info,
  const StringInfo *private_key,const StringInfo *ciphertext)
{
/*
  H(s) = SHA3-256(s), G(s) = SHA3-512(s), J(s) = SHAKE256(s,32), and PRF(s,b) = SHAKE256(s||b,128).
*/
#define HashH(message,length,digest) \
  HashKeccak(SHA3256Rate,0x06,message,length,(const unsigned char *) NULL,0,digest,32)
#define HashG(alpha,alpha_length,beta,beta_length,digest) \
  HashKeccak(SHA3512Rate,0x06,alpha,alpha_length,beta,beta_length,digest,64)
#define HashJ(alpha,alpha_length,beta,beta_length,digest) \
  HashKeccak(SHAKE256Rate,0x1F,alpha,alpha_length,beta,beta_length,digest,32)

  const unsigned char
    *c,
    *dk,
    *ek,
    *h,
    *z;

  size_t
    i;

  unsigned char
    digest[32],
    difference,
    k[MLKEMSharedSecretLength],
    kr[64],
    m[32],
    mask,
    rejection[MLKEMSharedSecretLength],
    verify[MLKEMCiphertextLength];

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,private_key != (const StringInfo *) NULL);
  WizardAssert(AuthenticateDomain,ciphertext != (const StringInfo *) NULL);
  if ((GetStringInfoLength(private_key) != MLKEMPrivateKeyLength) ||
      (GetStringInfoLength(ciphertext) != MLKEMCiphertextLength))
    return(WizardFalse);
  dk=GetStringInfoDatum(private_key);
  ek=dk+MLKEMK*MLKEMPolynomialBytes;
  h=ek+MLKEMPublicKeyLength;
  z=h+32;
  c=GetStringInfoDatum(ciphertext);
  /*
    Hash check: the embedded public key must hash to the embedded H(ek).
  */
  HashH(ek,MLKEMPublicKeyLength,digest);
  difference=0;
  for (i=0; i < 32; i++)
    difference|=digest[i] ^ h[i];
  if (difference != 0)
    return(WizardFalse);
  DecryptPKE(dk,c,m);
  HashG(m,32,h,32,kr);  /* K' || r' */
  HashJ(z,32,c,MLKEMCiphertextLength,rejection);
  EncryptPKE(ek,m,kr+32,verify);
  /*
    Constant-time select: K' if the re-encryption matches, else K-bar.
  */
  difference=0;
  for (i=0; i < MLKEMCiphertextLength; i++)
    difference|=c[i] ^ verify[i];
  mask=(unsigned char) (((unsigned int) difference-1) >> 8);  /* 0xff if 0 */
  for (i=0; i < MLKEMSharedSecretLength; i++)
    k[i]=(kr[i] & mask) | (rejection[i] & (unsigned char) ~mask);
  mlkem_info->shared_secret=SetMLKEMString(mlkem_info->shared_secret,k,MLKEMSharedSecretLength);
  mlkem_info->id=SetMLKEMString(mlkem_info->id,h,32);
  SecureWipe(k,sizeof(k));
  SecureWipe(kr,sizeof(kr));
  SecureWipe(m,sizeof(m));
  SecureWipe(rejection,sizeof(rejection));
  SecureWipe(verify,sizeof(verify));
  return(WizardTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y M L K E M I n f o                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyMLKEMInfo() zeros memory associated with the MLKEMInfo structure.
%
%  The format of the DestroyMLKEMInfo method is:
%
%      MLKEMInfo *DestroyMLKEMInfo(MLKEMInfo *mlkem_info)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
*/
WizardExport MLKEMInfo *DestroyMLKEMInfo(MLKEMInfo *mlkem_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  if (mlkem_info->random_info != (RandomInfo *) NULL)
    mlkem_info->random_info=DestroyRandomInfo(mlkem_info->random_info);
  if (mlkem_info->shared_secret != (StringInfo *) NULL)
    mlkem_info->shared_secret=DestroySecretString(mlkem_info->shared_secret);
  if (mlkem_info->public_key != (StringInfo *) NULL)
    mlkem_info->public_key=DestroyStringInfo(mlkem_info->public_key);
  if (mlkem_info->private_key != (StringInfo *) NULL)
    mlkem_info->private_key=DestroySecretString(mlkem_info->private_key);
  if (mlkem_info->id != (StringInfo *) NULL)
    mlkem_info->id=DestroyStringInfo(mlkem_info->id);
  if (mlkem_info->ciphertext != (StringInfo *) NULL)
    mlkem_info->ciphertext=DestroyStringInfo(mlkem_info->ciphertext);
  mlkem_info->signature=(~WizardSignature);
  mlkem_info=(MLKEMInfo *) RelinquishWizardMemory(mlkem_info);
  return(mlkem_info);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   E n c a p s u l a t e M L K E M                                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  EncapsulateMLKEM() generates a fresh shared secret and its ciphertext for
%  the holder of the given public (encapsulation) key (FIPS 203 algorithm 20).
%  It returns WizardFalse if the public key fails the FIPS 203 input checks.
%  On success the ciphertext, shared secret, and key id (the hash of the
%  public key) are set.
%
%  EncapsulateMLKEMFromSeed() is the deterministic variant (FIPS 203
%  algorithm 17) that takes the 32-byte message m explicitly.  It exists to
%  validate the implementation against known-answer tests: never use a seed
%  that is not fresh randomness.
%
%  The format of the EncapsulateMLKEM method is:
%
%      WizardBooleanType EncapsulateMLKEM(MLKEMInfo *mlkem_info,
%        const StringInfo *public_key)
%      WizardBooleanType EncapsulateMLKEMFromSeed(MLKEMInfo *mlkem_info,
%        const StringInfo *public_key,const StringInfo *seed)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
%    o public_key: The 1568-byte public key.
%
%    o seed: The 32-byte message m.
%
*/
WizardExport WizardBooleanType EncapsulateMLKEMFromSeed(MLKEMInfo *mlkem_info,
  const StringInfo *public_key,const StringInfo *seed)
{
  const unsigned char
    *ek;

  MLKEMPolynomial
    t;

  size_t
    i,
    j;

  unsigned char
    ciphertext[MLKEMCiphertextLength],
    h[32],
    kr[64];

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,public_key != (const StringInfo *) NULL);
  WizardAssert(AuthenticateDomain,seed != (const StringInfo *) NULL);
  if ((GetStringInfoLength(public_key) != MLKEMPublicKeyLength) ||
      (GetStringInfoLength(seed) != MLKEMSeedLength))
    return(WizardFalse);
  ek=GetStringInfoDatum(public_key);
  /*
    Modulus check: every encoded coefficient of t_hat must be less than q.
  */
  for (i=0; i < MLKEMK; i++)
  {
    DecodeMLKEMPolynomial(ek+i*MLKEMPolynomialBytes,12,&t);
    for (j=0; j < MLKEMN; j++)
      if (t.coefficients[j] >= MLKEMQ)
        return(WizardFalse);
  }
  HashH(ek,MLKEMPublicKeyLength,h);
  HashG(GetStringInfoDatum(seed),MLKEMSeedLength,h,32,kr);  /* K || r */
  EncryptPKE(ek,GetStringInfoDatum(seed),kr+32,ciphertext);
  mlkem_info->ciphertext=SetMLKEMString(mlkem_info->ciphertext,ciphertext,MLKEMCiphertextLength);
  mlkem_info->shared_secret=SetMLKEMString(mlkem_info->shared_secret,kr,MLKEMSharedSecretLength);
  mlkem_info->id=SetMLKEMString(mlkem_info->id,h,32);
  SecureWipe(kr,sizeof(kr));
  return(WizardTrue);
}

WizardExport WizardBooleanType EncapsulateMLKEM(MLKEMInfo *mlkem_info,const StringInfo *public_key)
{
  StringInfo
    *seed;

  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  if (mlkem_info->random_info == (RandomInfo *) NULL)
    mlkem_info->random_info=AcquireRandomInfo(MLKEMRandomHash);
  seed=GetRandomKey(mlkem_info->random_info,MLKEMSeedLength);
  if (seed == (StringInfo *) NULL)
    return(WizardFalse);
  status=EncapsulateMLKEMFromSeed(mlkem_info,public_key,seed);
  seed=DestroySecretString(seed);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e n e r a t e M L K E M K e y s                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GenerateMLKEMKeys() generates an ML-KEM-1024 key pair (FIPS 203 algorithm
%  19).  On success the public key, private key, and key id (the hash of the
%  public key) are set.
%
%  GenerateMLKEMKeysFromSeed() is the deterministic variant (FIPS 203
%  algorithm 16) that takes the 32-byte seeds d and z explicitly.  It exists
%  to validate the implementation against known-answer tests: never use seeds
%  that are not fresh randomness.
%
%  The format of the GenerateMLKEMKeys method is:
%
%      WizardBooleanType GenerateMLKEMKeys(MLKEMInfo *mlkem_info)
%      WizardBooleanType GenerateMLKEMKeysFromSeed(MLKEMInfo *mlkem_info,
%        const StringInfo *d,const StringInfo *z)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
%    o d: The 32-byte K-PKE seed.
%
%    o z: The 32-byte implicit rejection seed.
%
*/

static void EncodeMLKEMVector(const MLKEMPolynomial *v,unsigned char *bytes)
{
  size_t
    i;

  /*
    Encode a vector of k polynomials with ByteEncode_12.
  */
  for (i=0; i < MLKEMK; i++)
    EncodeMLKEMPolynomial(v+i,12,bytes+i*MLKEMPolynomialBytes);
}

static void GeneratePKEKeys(const unsigned char *d,unsigned char *public_key,
  unsigned char *private_key)
{
  MLKEMPolynomial
    a,
    e[MLKEMK],
    s[MLKEMK],
    t[MLKEMK];

  size_t
    i,
    j;

  unsigned char
    k,
    nonce,
    seeds[64];

  /*
    K-PKE.KeyGen (FIPS 203 algorithm 13).
  */
  k=MLKEMK;
  HashG(d,MLKEMSeedLength,&k,1,seeds);  /* rho || sigma */
  nonce=0;
  for (i=0; i < MLKEMK; i++)
    SampleMLKEMNoise(seeds+32,nonce++,s+i);
  for (i=0; i < MLKEMK; i++)
    SampleMLKEMNoise(seeds+32,nonce++,e+i);
  for (i=0; i < MLKEMK; i++)
  {
    ForwardNTT(s+i);
    ForwardNTT(e+i);
  }
  for (i=0; i < MLKEMK; i++)
  {
    t[i]=e[i];
    for (j=0; j < MLKEMK; j++)
    {
      SampleMLKEMMatrix(seeds,i,j,&a);
      MultiplyAccumulateNTT(t+i,&a,s+j);
    }
  }
  EncodeMLKEMVector(t,public_key);
  (void) memcpy(public_key+MLKEMK*MLKEMPolynomialBytes,seeds,32);
  EncodeMLKEMVector(s,private_key);
  SecureWipe(s,sizeof(s));
  SecureWipe(e,sizeof(e));
  SecureWipe(seeds,sizeof(seeds));
}

WizardExport WizardBooleanType GenerateMLKEMKeysFromSeed(MLKEMInfo *mlkem_info,
  const StringInfo *d,const StringInfo *z)
{
  unsigned char
    *dk,
    *ek;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  WizardAssert(AuthenticateDomain,d != (const StringInfo *) NULL);
  WizardAssert(AuthenticateDomain,z != (const StringInfo *) NULL);
  if ((GetStringInfoLength(d) != MLKEMSeedLength) ||
      (GetStringInfoLength(z) != MLKEMSeedLength))
    return(WizardFalse);
  if (mlkem_info->public_key != (StringInfo *) NULL)
    mlkem_info->public_key=DestroyStringInfo(mlkem_info->public_key);
  if (mlkem_info->private_key != (StringInfo *) NULL)
    mlkem_info->private_key=DestroySecretString(mlkem_info->private_key);
  mlkem_info->public_key=AcquireStringInfo(MLKEMPublicKeyLength);
  mlkem_info->private_key=AcquireStringInfo(MLKEMPrivateKeyLength);
  ek=GetStringInfoDatum(mlkem_info->public_key);
  dk=GetStringInfoDatum(mlkem_info->private_key);
  /*
    dk = dk_pke || ek || H(ek) || z.
  */
  GeneratePKEKeys(GetStringInfoDatum(d),ek,dk);
  (void) memcpy(dk+MLKEMK*MLKEMPolynomialBytes,ek,MLKEMPublicKeyLength);
  HashH(ek,MLKEMPublicKeyLength,dk+MLKEMK*MLKEMPolynomialBytes+MLKEMPublicKeyLength);
  (void) memcpy(dk+MLKEMK*MLKEMPolynomialBytes+MLKEMPublicKeyLength+32,
    GetStringInfoDatum(z),MLKEMSeedLength);
  mlkem_info->id=SetMLKEMString(mlkem_info->id,dk+MLKEMK*MLKEMPolynomialBytes+
    MLKEMPublicKeyLength,32);
  return(WizardTrue);
}

WizardExport WizardBooleanType GenerateMLKEMKeys(MLKEMInfo *mlkem_info)
{
  StringInfo
    *d,
    *z;

  WizardBooleanType
    status;

  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  if (mlkem_info->random_info == (RandomInfo *) NULL)
    mlkem_info->random_info=AcquireRandomInfo(MLKEMRandomHash);
  d=GetRandomKey(mlkem_info->random_info,MLKEMSeedLength);
  z=GetRandomKey(mlkem_info->random_info,MLKEMSeedLength);
  status=WizardFalse;
  if ((d != (StringInfo *) NULL) && (z != (StringInfo *) NULL))
    status=GenerateMLKEMKeysFromSeed(mlkem_info,d,z);
  if (d != (StringInfo *) NULL)
    d=DestroySecretString(d);
  if (z != (StringInfo *) NULL)
    z=DestroySecretString(z);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M L K E M C i p h e r t e x t                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMLKEMCiphertext() returns the ciphertext from the last encapsulation.
%
%  The format of the GetMLKEMCiphertext method is:
%
%      const StringInfo *GetMLKEMCiphertext(const MLKEMInfo *mlkem_info)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
*/
WizardExport const StringInfo *GetMLKEMCiphertext(const MLKEMInfo *mlkem_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  return(mlkem_info->ciphertext);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M L K E M K e y I d                                                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMLKEMKeyId() returns the key id: the 32-byte SHA3-256 hash of the public
%  key, as embedded in the private key by FIPS 203.
%
%  The format of the GetMLKEMKeyId method is:
%
%      const StringInfo *GetMLKEMKeyId(const MLKEMInfo *mlkem_info)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
*/
WizardExport const StringInfo *GetMLKEMKeyId(const MLKEMInfo *mlkem_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  return(mlkem_info->id);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M L K E M P r i v a t e K e y                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMLKEMPrivateKey() returns the generated private (decapsulation) key.
%
%  The format of the GetMLKEMPrivateKey method is:
%
%      const StringInfo *GetMLKEMPrivateKey(const MLKEMInfo *mlkem_info)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
*/
WizardExport const StringInfo *GetMLKEMPrivateKey(const MLKEMInfo *mlkem_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  return(mlkem_info->private_key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M L K E M P u b l i c K e y                                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMLKEMPublicKey() returns the generated public (encapsulation) key.
%
%  The format of the GetMLKEMPublicKey method is:
%
%      const StringInfo *GetMLKEMPublicKey(const MLKEMInfo *mlkem_info)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
*/
WizardExport const StringInfo *GetMLKEMPublicKey(const MLKEMInfo *mlkem_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  return(mlkem_info->public_key);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M L K E M S h a r e d S e c r e t                                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMLKEMSharedSecret() returns the 32-byte shared secret from the last
%  encapsulation or decapsulation.
%
%  The format of the GetMLKEMSharedSecret method is:
%
%      const StringInfo *GetMLKEMSharedSecret(const MLKEMInfo *mlkem_info)
%
%  A description of each parameter follows:
%
%    o mlkem_info: The ML-KEM info.
%
*/
WizardExport const StringInfo *GetMLKEMSharedSecret(const MLKEMInfo *mlkem_info)
{
  (void) LogWizardEvent(TraceEvent,GetWizardModule(),"...");
  WizardAssert(AuthenticateDomain,mlkem_info != (MLKEMInfo *) NULL);
  WizardAssert(AuthenticateDomain,mlkem_info->signature == WizardSignature);
  return(mlkem_info->shared_secret);
}
