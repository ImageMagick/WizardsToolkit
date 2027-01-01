# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/)
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

Cipher protocol 1.1 and keyring protocol 1.2.  Content enciphered with
protocol 1.0, and keys created with keyring protocol 1.0 or 1.1, are no longer
supported: decipher them with an earlier release and encipher them again.

### Security

- CTR and OFB modes reused the same keystream for every chunk of a file (each
  chunk restarted from the content nonce).  Each chunk now has its own nonce
  (the content nonce plus chunk*2^32), so no counter block or IV repeats.
- The Chacha cipher XORed every block with one fixed keystream block (its
  counter and nonce words were never set).  `EncipherChachaBlock()` is now the
  RFC 8439 ChaCha20 block function, keyed per block from the counter block.
  Chacha is a stream cipher: `encipher` rejects it with the CBC and ECB modes.
- Chunk HMACs now bind the SHA-256 digest of the cipher properties, the chunk
  number, and a final-chunk flag: altered properties and reordered,
  duplicated, dropped, or truncated chunks are detected.  Digests are
  compared in constant time.
- Keyring keys are wrapped under a key derived from the passphrase with
  PBKDF2-HMAC-SHA256 (600,000 iterations, `DerivePassphraseKey()`), instead
  of the raw passphrase.
- SHA3 hashes now follow FIPS 202 (they computed the original Keccak padding),
  and HMAC-SHA3 uses the sponge rate as its block size.  `SHA3` is an alias
  for SHA3-256.
- `decipher` refuses content that has no HMAC unless `-hmac None` is given.
  The cipher properties are not keyed, so anyone could rewrite them to say
  there is no HMAC and then alter the ciphertext undetected.
- `encipher -cipher Chacha` keyed the cipher with only 128 bits at the default
  key length of 512 bits; it now always uses a 256-bit key.
- Parsing the cipher properties wrote one byte past a stack buffer when a key
  name was `WizardPathExtent` characters or longer.  The properties size is
  now limited to 1 MiB, and LZMA decompression to the memory level 9 requires.
- `digest -authenticate` ran a shell command if a digest file named a content
  path that begins with `|`; it now refuses.
- `digest -authenticate` wrote one byte past a stack buffer when a key name was
  `WizardPathExtent` characters or longer.
- ML-KEM key generation and encapsulation seeds are zeroed before their memory
  is released.
- The random reservoir and the initial generator nonce were always zero.  They
  are now derived from the gathered entropy with a labeled HMAC.
- Passphrases, secret keys, private keys, and shared secrets are zeroed before
  their memory is released.

### Fixed

- `encipher` and `decipher` destroyed the input when both filenames named the
  same file; they now refuse.
- `encipher` and `decipher` exited with status 0 and left truncated output if
  the last buffered write failed (e.g. a full disk).
- `decipher` no longer truncates or removes an existing output file when the
  content is not recognized or authentication fails.
- `cipher-info` and `decipher` looped forever on binary content, and
  `cipher-info` exited with status 0 if a file could not be opened.
- The documented `-random` option was not recognized.
- `encipher` did not escape XML markup characters in the filename.
- `decipher` reported a spurious error when writing to standard output.
- The utilities failed an assertion if the home directory was not writable.
- `--without-bzlib` and `--without-zlib` failed to link.
- `make check` failed when building outside the source directory, and the
  `decipher` test compared a file with itself.
- `decipher` corrupted or rejected content whose final chunk was a multiple
  of the cipher block size (the padding block was zeroed before it was
  written).  Every chunk now carries its own padding (none in CFB mode), and
  padding is validated before it is stripped.
- `encipher -key-length` read the option name instead of its value, so the
  key length was 0 and `encipher` wrote an empty file.  The value is now
  parsed and validated (256 to 2048 bits).
- The utilities exited with status 0 after a failure that raised no
  exception.
- `keyring -export` failed an assertion and freed its arguments twice; it now
  exports the key from the named (or default) keyring.
- `decipher` and `encipher` remove a partial output file when they fail.
- The cipher properties parser looped forever on an element outside the
  `cipher:` namespace, ignored the protocol element, and accepted any chunk
  size; the protocol is now checked and chunk sizes are limited to 1 GiB.
- `IsEventLogging()` searched the log configuration under a lock on every
  `LogWizardEvent()` call; the result is now cached, which makes
  call-intensive work such as PBKDF2 about 3.7 times faster.
- Error messages no longer append an unrelated `strerror(errno)`.
- `digest -authenticate` always reported failure (its status was never set);
  it now fails only when a digest does not match or a file is missing.  It
  also freed its arguments twice on error.
- `digest` read each buffer of content into a buffer shrunk to the previous
  read's length, overflowing the heap after a short read (pipes, FIFOs).
- Twofish shifted bytes into the sign bit of an `int` (undefined behavior).
- Memory leaks in `digest`, `keyring`, and the `decipher` error paths.
- Adding a key to a file that is not a keyring overwrote the start of the file,
  and adding one to a damaged keyring enciphered content that could never be
  deciphered; both now fail and leave the file as it was.  A partial record is
  removed if a keyring write fails.
- `keyring` overwrote a keyring named as its output file (e.g.
  `keyring my.xdm`), losing its keys; it now refuses.
- `keyring -list type`, `keyring -help`, and `digest -list type` created or
  truncated a file named after their last argument.
- `digest -authenticate` looped forever on binary content, and could not open
  content whose path includes whitespace or XML markup characters.
- `digest` and `keyring` aborted if the hash was `None` or `Undefined`.
- `make -j check` ran tests before the tests that create their input.

### Performance

- Deriving a key from a passphrase is about 2.5 times faster, AES 1.8 times, and
  SHA-3 4 times (x86-64, gcc -O2).

### Added

- ML-KEM-1024 (FIPS 203) post-quantum key encapsulation in `wizard/mlkem.c`,
  with a self-contained FIPS 202 Keccak (SHA3-256, SHA3-512, SHAKE128,
  SHAKE256), implicit rejection, and the FIPS 203 public and private key
  input checks.  Verified against the C2SP/CCTV accumulated ML-KEM-1024
  vectors (10,000 iterations).
- Public key authentication (`-authenticate Public`) in `wizard/public.c`:
  content is enciphered to a recipient's ML-KEM-1024 public key and
  deciphered with the passphrase-protected private key in their keyring.
  Content cipher keys are derived with the NIST SP 800-108 counter-mode KDF.
- `keyring -generate public.key` creates a key pair; `encipher -public-key
  public.key` enciphers to it.
- `GenerateAuthenticateKeyPair()`, `GetAuthenticateEncapsulation()`,
  `SetAuthenticateEncapsulation()`, `SetAuthenticatePublicKey()`, and
  `DerivePassphraseKey()`.
- Known-answer tests in `tests/validate` for ML-KEM-1024, ChaCha20
  (RFC 8439), SHA3-256 (FIPS 202), and PBKDF2-HMAC-SHA256, and the
  `utilities/tests/public.tap` round-trip test.
