# MQ-W-OTS+

Use of AI Tools. We used ChatGPT to assist with parts of this package. The assistance included drafting code based on our specifications, debugging implementation issues, and improving code clarity. The code was reviewed, modified, and validated by the authors against the algorithms and mathematical specifications described in the paper.

This package contains a C implementation and benchmark for MQ-W-OTS+. 

It supports two public-key representations:

1. Compressed public key: the public key stores a 16-byte public MQ seed.  The expanded quadratic, linear, and constant MQ coefficients are generated from that seed. 
2. Uncompressed public key: the public key stores the expanded MQ coefficient bytes directly.  In this mode, the key itself is the full coefficient block, so key generation and verification do not expand coefficients from a seed.

In this package, the wots+ implementation primarily references the code from https://github.com/XMSS/xmss-reference, and the 4-round AES implementation primarily references the code from https://eprint.iacr.org/2020/1123.pdf. The multivariate quadratic polynomial evaluation is adapted from the method of UOV's verification (UOV's implementation only handles homogeneous quadratic polynomials, whereas ours handles non-homogeneous quadratic polynomials). The AVX2 acceleration for the multivariate quadratic polynomial evaluation is also based on the UOV code. UOV website: https://www.uovsig.org/



The benchmark reports the requested MQ-W-OTS+ performance data:

- public-key representation mode
- MQ parameter set and OID
- number of MQ equations `m`
- number of MQ variables `n`
- output byte length of the MQ function `f`
- field size `q`
- public key size
- secret key size
- signature size
- average key generation time
- average signature generation time
- average signature verification time

The WOTS+ parameter is `w = 16`.  The message input to the WOTS+ signing API is a 32-byte digest, so `wots_len = 64 + 3 = 67` for all parameter sets.

## Coefficient handling and timing convention

### Compressed public-key mode

The public MQ seed is stored in the public key.  The expanded MQ coefficient arrays are not stored in the public key.

Timing convention:

1. Key generation samples the public MQ seed, expands it into the full quadratic, linear, and constant coefficient arrays, and keeps those arrays in the signer context.
2. Signing is performed by the key owner and reuses the coefficient arrays produced during key generation.  Signing does not expand the coefficients again.
3. Verification receives only the public key, signature, and message digest.  Therefore verification expands the coefficient arrays from the public MQ seed before recovering the WOTS+ public chains.

The benchmark uses separate signer and verifier parameter contexts.  Therefore the measured compressed-mode key generation time includes coefficient expansion, the measured signing time excludes coefficient expansion, and the measured verification time includes coefficient expansion.

Compressed public-key layout:

```text
bitmasks || public MQ seed || final WOTS+ chain values
```

### Uncompressed public-key mode

The public key directly stores the expanded MQ coefficient block.

Timing convention:

1. Key generation samples the bitmasks, the full MQ coefficient block, and the WOTS+ secret chain values.  It does not expand coefficients from a seed.
2. Signing uses the coefficient block already present in the public key.  No seed-to-coefficient expansion is performed.
3. Verification uses the coefficient block already present in the public key.  No seed-to-coefficient expansion is performed.

Uncompressed public-key layout:

```text
bitmasks || MQ coefficients || final WOTS+ chain values
```

where `MQ coefficients` is:

```text
quadratic coefficients || linear coefficients || constant coefficients
```

In the uncompressed implementation, the MQ chain function evaluates the stored MQ map directly on the masked chain value `chain_value XOR bitmask`; no public seed is prepended to the MQ input.

## Supported parameter sets and sizes

The OIDs below are local identifiers for this implementation.

| Parameter set | OID | equations `m` | variables `n` | `f` output bytes | `q` | MQ coefficient bytes | compressed public key bytes | uncompressed public key bytes | secret key bytes | signature bytes |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| MQ2-M256-N256-F32 | 0x4d510001 | 256 | 256 | 32 | 2 | 1060896 | 2640 | 1063520 | 2144 | 2144 |
| MQ2-M248-N248-F31 | 0x4d510002 | 248 | 248 | 31 | 2 | 964875 | 2558 | 967417 | 2077 | 2077 |
| MQ4-M136-N136-F34 | 0x4d510003 | 136 | 136 | 34 | 4 | 321402 | 2804 | 324190 | 2278 | 2278 |
| MQ16-M96-N96-F48 | 0x4d510004 | 96 | 96 | 48 | 16 | 228144 | 3952 | 232080 | 3216 | 3216 |
| MQ256-M88-N88-F88 | 0x4d510005 | 88 | 88 | 88 | 256 | 352440 | 7232 | 359656 | 5896 | 5896 |

## Requirements

- Linux or another POSIX-like system with `/dev/urandom`.
- GCC or Clang.
- An x86-64 CPU with AVX2 support.
- `make`.

The default build uses `-mavx2` because the MQ evaluation code uses AVX2 intrinsics.

## Build

```sh
make
```

This creates:

```sh
./mq_wots_plus_bench
```

To remove the executable:

```sh
make clean
```

## Run

Run the original compressed-public-key benchmark over all supported parameter sets with 500 iterations each:

```sh
./mq_wots_plus_bench
```

This is equivalent to:

```sh
./mq_wots_plus_bench --compressed --all 500
```

Run the uncompressed-public-key benchmark over all supported parameter sets with 500 iterations each:

```sh
./mq_wots_plus_bench --uncompressed --all 500
```

Run both modes over all supported parameter sets with 500 iterations each:

```sh
./mq_wots_plus_bench --both --all 500
```

Run all parameter sets with a custom iteration count:

```sh
./mq_wots_plus_bench --compressed --all 100
./mq_wots_plus_bench --uncompressed --all 100
./mq_wots_plus_bench --both --all 100
```

Run one parameter set with 500 iterations:

```sh
./mq_wots_plus_bench MQ2-M256-N256-F32 500
./mq_wots_plus_bench --uncompressed MQ2-M256-N256-F32 500
./mq_wots_plus_bench --both MQ2-M256-N256-F32 500
```

The supported parameter-set names are:

```sh
./mq_wots_plus_bench MQ2-M256-N256-F32 500
./mq_wots_plus_bench MQ2-M248-N248-F31 500
./mq_wots_plus_bench MQ4-M136-N136-F34 500
./mq_wots_plus_bench MQ16-M96-N96-F48 500
./mq_wots_plus_bench MQ256-M88-N88-F88 500
```

List the supported parameter sets and both public-key sizes:

```sh
./mq_wots_plus_bench --list
```

## Output format

A benchmark block has this form.  Timing numbers depend on the machine.

```text
MQ-W-OTS+ performance result
parameter_set: MQ2-M256-N256-F32
oid: 0x4d510001
public_key_mode: compressed_seed
coefficient_key_material: public_seed
mq_function: MQ2
equations_m: 256
variables_n: 256
f_output_bytes: 32
q: 2
key_seed_bytes: 16
wots_w: 16
wots_len: 67
mq_coefficient_bytes: 1060896
public_key_bytes: 2640
secret_key_bytes: 2144
signature_bytes: 2144
iterations: 500
coefficient_expansion_in_keygen: yes
coefficient_expansion_in_sign: no
coefficient_expansion_in_verify: yes
avg_keygen_cycles: ...
avg_sign_cycles: ...
avg_verify_cycles: ...
avg_keygen_us: ...
avg_sign_us: ...
avg_verify_us: ...
verification: ok
```

For uncompressed mode, `public_key_mode` is `uncompressed_coefficients`, `coefficient_key_material` is `full_coefficients`, `key_seed_bytes` is `0`, and all three `coefficient_expansion_in_*` fields are `no`.

## Public API

The API is declared in `src/mq_wots.h`.

The compressed-public-key API is:

```c
int mq_wots_keygen(mq_wots_params *params,
                   unsigned char *public_key,
                   unsigned char *secret_key);

int mq_wots_sign(mq_wots_params *params,
                 const unsigned char *public_key,
                 const unsigned char *secret_key,
                 const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                 unsigned char *signature);

int mq_wots_verify(mq_wots_params *params,
                   const unsigned char *public_key,
                   const unsigned char *signature,
                   const unsigned char message_digest[MQ_WOTS_MSG_BYTES]);
```

The uncompressed-public-key API is:

```c
int mq_wots_keygen_uncompressed(mq_wots_params *params,
                                unsigned char *public_key,
                                unsigned char *secret_key);

int mq_wots_sign_uncompressed(mq_wots_params *params,
                              const unsigned char *public_key,
                              const unsigned char *secret_key,
                              const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                              unsigned char *signature);

int mq_wots_verify_uncompressed(mq_wots_params *params,
                                const unsigned char *public_key,
                                const unsigned char *signature,
                                const unsigned char message_digest[MQ_WOTS_MSG_BYTES]);
```

There are also public-chain recovery helpers:

```c
int mq_wots_pk_from_sig(mq_wots_params *params,
                        const unsigned char *public_key,
                        const unsigned char *signature,
                        const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                        unsigned char *derived_public_chains);

int mq_wots_pk_from_sig_uncompressed(mq_wots_params *params,
                                     const unsigned char *public_key,
                                     const unsigned char *signature,
                                     const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                                     unsigned char *derived_public_chains);
```

Size helpers:

```c
size_t mq_wots_public_key_bytes(const mq_wots_params *params);
size_t mq_wots_public_key_bytes_uncompressed(const mq_wots_params *params);
size_t mq_wots_secret_key_bytes(const mq_wots_params *params);
size_t mq_wots_signature_bytes(const mq_wots_params *params);
```


The message input is a 32-byte digest.  Hash an external message to 32 bytes before calling the signing or verification API.

## Source files

- `src/mq_wots.c`, `src/mq_wots.h`: MQ-W-OTS+ key generation, signing, public-key recovery, and verification for both compressed and uncompressed public-key modes.
- `src/mq_wots_params.c`, `src/mq_wots_params.h`: supported parameters, OID lookup, coefficient state tracking, and size calculations for both public-key sizes.
- `src/mq.c`, `src/mq.h`: MQ2, MQ4, MQ16, and MQ256 evaluation.
- `src/prng.c`, `src/prng.h`: coefficient-expansion PRNG used by compressed-public-key mode.
- `src/aes128_4r_ffs.c`, `src/aes128_4r_ffs.h`: 4-round AES-128 primitive used by the PRNG.
- `src/randombytes.c`, `src/randombytes.h`: operating-system randomness wrapper.
- `src/benchmark.c`: command-line benchmark and correctness test for compressed, uncompressed, and combined mode runs.
