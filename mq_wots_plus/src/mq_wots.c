#include "mq_wots.h"

#include "mq.h"
#include "prng.h"
#include "randombytes.h"

#include <stdlib.h>
#include <string.h>

static size_t public_key_core_offset(const mq_wots_params *params)
{
    return mq_wots_bitmask_bytes(params) + params->key_seed_bytes;
}

static size_t public_key_uncompressed_coefficients_offset(const mq_wots_params *params)
{
    return mq_wots_bitmask_bytes(params);
}

static size_t public_key_uncompressed_core_offset(const mq_wots_params *params)
{
    return mq_wots_bitmask_bytes(params) + params->mq_coef_bytes;
}

static const unsigned char *public_key_seed(const mq_wots_params *params, const unsigned char *public_key)
{
    return public_key + mq_wots_bitmask_bytes(params);
}

static unsigned char *public_key_uncompressed_coefficients(const mq_wots_params *params, unsigned char *public_key)
{
    return public_key + public_key_uncompressed_coefficients_offset(params);
}

static const unsigned char *public_key_uncompressed_coefficients_const(const mq_wots_params *params,
                                                                       const unsigned char *public_key)
{
    return public_key + public_key_uncompressed_coefficients_offset(params);
}

/*
 * Compressed-public-key mode: expand the public MQ seed into the full set of
 * quadratic, linear, and constant coefficients. Key generation performs this
 * expansion for the signer. Verification performs it again from the seed stored
 * in the public key. Signing reuses the coefficient cache produced during key
 * generation.
 */
static int prepare_mq_coefficients(mq_wots_params *params, const unsigned char *key_seed)
{
    prng_publicinputs_t prng;

    if (params == NULL || key_seed == NULL || params->mq_coef == NULL) {
        return -1;
    }
    if (params->key_seed_bytes != AES128CTR_KEYLEN) {
        return -1;
    }
    if (prng_set_publicinputs(&prng, key_seed) != 0) {
        return -1;
    }
    if (prng_gen_publicinputs(&prng, params->mq_coef, params->mq_coef_bytes) < 0) {
        return -1;
    }

    params->trimat = params->mq_coef;
    params->linitem = params->trimat + params->trimat_bytes;
    params->conitem = params->linitem + params->linterm_bytes;
    memcpy(params->coefficient_seed, key_seed, params->key_seed_bytes);
    params->coefficients_ready = 1;
    params->coefficient_mode = MQ_WOTS_COEFF_MODE_SEED;
    return 0;
}

/*
 * Uncompressed-public-key mode: the public key directly contains the expanded
 * MQ coefficient array. No PRNG expansion is performed; we just point the MQ
 * parameter context at the coefficient block inside the public key.
 */
static int prepare_mq_coefficients_from_public_key(mq_wots_params *params,
                                                   const unsigned char *coefficients)
{
    if (params == NULL || coefficients == NULL) {
        return -1;
    }

    params->trimat = (unsigned char *)coefficients;
    params->linitem = params->trimat + params->trimat_bytes;
    params->conitem = params->linitem + params->linterm_bytes;
    params->coefficients_ready = 1;
    params->coefficient_mode = MQ_WOTS_COEFF_MODE_UNCOMPRESSED_PUBLIC_KEY;
    memset(params->coefficient_seed, 0, sizeof(params->coefficient_seed));
    return 0;
}

static int coefficients_match_public_key(const mq_wots_params *params, const unsigned char *public_key)
{
    const unsigned char *seed;

    if (params == NULL || public_key == NULL || !params->coefficients_ready) {
        return 0;
    }
    if (params->coefficient_mode != MQ_WOTS_COEFF_MODE_SEED) {
        return 0;
    }
    seed = public_key_seed(params, public_key);
    return memcmp(params->coefficient_seed, seed, params->key_seed_bytes) == 0;
}

static int mq_hash_f(const mq_wots_params *params,
                     const unsigned char *key_prefix,
                     size_t key_prefix_bytes,
                     unsigned char *out,
                     const unsigned char *in,
                     const unsigned char *bitmask)
{
    unsigned char buf[MQ_WOTS_MAX_KEY_SEED_BYTES + 128u];

    if (params == NULL || out == NULL || in == NULL || bitmask == NULL) {
        return -1;
    }
    if (key_prefix_bytes != 0u && key_prefix == NULL) {
        return -1;
    }
    if (!params->coefficients_ready) {
        return -1;
    }
    if (key_prefix_bytes + params->f_output_bytes > sizeof(buf)) {
        return -1;
    }

    if (key_prefix_bytes != 0u) {
        memcpy(buf, key_prefix, key_prefix_bytes);
    }
    for (unsigned int i = 0; i < params->f_output_bytes; i++) {
        buf[key_prefix_bytes + i] = in[i] ^ bitmask[i];
    }

    switch (params->func) {
    case MQ_WOTS_FUNC_MQ2:
        MultiQuad2(out, params->trimat, params->linitem, params->conitem, buf, params->mq_variables);
        return 0;
    case MQ_WOTS_FUNC_MQ4:
        MultiQuad4(out, params->trimat, params->linitem, params->conitem, buf, params->mq_variables);
        return 0;
    case MQ_WOTS_FUNC_MQ16:
        MultiQuad16(out, params->trimat, params->linitem, params->conitem, buf, params->mq_variables);
        return 0;
    case MQ_WOTS_FUNC_MQ256:
        MultiQuad256(out, params->trimat, params->linitem, params->conitem, buf, params->mq_variables);
        return 0;
    default:
        return -1;
    }
}

static int gen_chain(const mq_wots_params *params,
                     const unsigned char *key_prefix,
                     size_t key_prefix_bytes,
                     unsigned char *out,
                     const unsigned char *in,
                     unsigned int start,
                     unsigned int steps,
                     const unsigned char *bitmasks)
{
    if (params == NULL || out == NULL || in == NULL || bitmasks == NULL) {
        return -1;
    }

    memcpy(out, in, params->f_output_bytes);
    for (unsigned int i = start; i < start + steps && i < params->wots_w - 1u; i++) {
        if (mq_hash_f(params,
                      key_prefix,
                      key_prefix_bytes,
                      out,
                      out,
                      bitmasks + (size_t)i * params->f_output_bytes) != 0) {
            return -1;
        }
    }
    return 0;
}

static void ull_to_bytes(unsigned char *out, size_t outlen, unsigned long long in)
{
    for (size_t i = outlen; i > 0; i--) {
        out[i - 1u] = (unsigned char)(in & 0xffu);
        in >>= 8;
    }
}

static void base_w(const mq_wots_params *params,
                   int *output,
                   unsigned int out_len,
                   const unsigned char *input)
{
    unsigned int in = 0;
    unsigned int out = 0;
    unsigned char total = 0;
    int bits = 0;

    for (unsigned int consumed = 0; consumed < out_len; consumed++) {
        if (bits == 0) {
            total = input[in++];
            bits += 8;
        }
        bits -= (int)params->wots_log_w;
        output[out++] = (total >> bits) & (int)(params->wots_w - 1u);
    }
}

static void wots_checksum(const mq_wots_params *params,
                          int *csum_base_w,
                          const int *msg_base_w)
{
    int csum = 0;
    unsigned char csum_bytes[(3u * MQ_WOTS_LOG_W + 7u) / 8u];

    for (unsigned int i = 0; i < params->wots_len1; i++) {
        csum += (int)params->wots_w - 1 - msg_base_w[i];
    }

    csum <<= (8 - (int)((params->wots_len2 * params->wots_log_w) % 8u));
    ull_to_bytes(csum_bytes, sizeof(csum_bytes), (unsigned long long)csum);
    base_w(params, csum_base_w, params->wots_len2, csum_bytes);
}

static void chain_lengths(const mq_wots_params *params,
                          int *lengths,
                          const unsigned char message_digest[MQ_WOTS_MSG_BYTES])
{
    base_w(params, lengths, params->wots_len1, message_digest);
    wots_checksum(params, lengths + params->wots_len1, lengths);
}

int mq_wots_keygen(mq_wots_params *params, unsigned char *public_key, unsigned char *secret_key)
{
    unsigned char *bitmasks;
    unsigned char *key_seed;
    unsigned char *public_chains;

    if (params == NULL || public_key == NULL || secret_key == NULL) {
        return -1;
    }

    bitmasks = public_key;
    key_seed = public_key + mq_wots_bitmask_bytes(params);
    public_chains = public_key + public_key_core_offset(params);

    if (randombytes(key_seed, params->key_seed_bytes) != 0) {
        return -1;
    }
    if (randombytes(bitmasks, mq_wots_bitmask_bytes(params)) != 0) {
        return -1;
    }
    if (randombytes(secret_key, mq_wots_secret_key_bytes(params)) != 0) {
        return -1;
    }

    if (prepare_mq_coefficients(params, key_seed) != 0) {
        return -1;
    }

    for (unsigned int i = 0; i < params->wots_len; i++) {
        if (gen_chain(params,
                      key_seed,
                      params->key_seed_bytes,
                      public_chains + (size_t)i * params->f_output_bytes,
                      secret_key + (size_t)i * params->f_output_bytes,
                      0u,
                      params->wots_w - 1u,
                      bitmasks) != 0) {
            return -1;
        }
    }
    return 0;
}

int mq_wots_keygen_uncompressed(mq_wots_params *params, unsigned char *public_key, unsigned char *secret_key)
{
    unsigned char *bitmasks;
    unsigned char *coefficients;
    unsigned char *public_chains;

    if (params == NULL || public_key == NULL || secret_key == NULL) {
        return -1;
    }

    bitmasks = public_key;
    coefficients = public_key_uncompressed_coefficients(params, public_key);
    public_chains = public_key + public_key_uncompressed_core_offset(params);

    if (randombytes(bitmasks, mq_wots_bitmask_bytes(params)) != 0) {
        return -1;
    }
    if (randombytes(coefficients, params->mq_coef_bytes) != 0) {
        return -1;
    }
    if (randombytes(secret_key, mq_wots_secret_key_bytes(params)) != 0) {
        return -1;
    }

    if (prepare_mq_coefficients_from_public_key(params, coefficients) != 0) {
        return -1;
    }

    for (unsigned int i = 0; i < params->wots_len; i++) {
        if (gen_chain(params,
                      NULL,
                      0u,
                      public_chains + (size_t)i * params->f_output_bytes,
                      secret_key + (size_t)i * params->f_output_bytes,
                      0u,
                      params->wots_w - 1u,
                      bitmasks) != 0) {
            return -1;
        }
    }
    return 0;
}

int mq_wots_sign(mq_wots_params *params,
                 const unsigned char *public_key,
                 const unsigned char *secret_key,
                 const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                 unsigned char *signature)
{
    int *lengths;
    const unsigned char *bitmasks;
    const unsigned char *key_seed;
    int ret = 0;

    if (params == NULL || public_key == NULL || secret_key == NULL || message_digest == NULL || signature == NULL) {
        return -1;
    }
    if (!coefficients_match_public_key(params, public_key)) {
        return -1;
    }

    bitmasks = public_key;
    key_seed = public_key_seed(params, public_key);
    lengths = (int *)calloc(params->wots_len, sizeof(int));
    if (lengths == NULL) {
        return -1;
    }
    chain_lengths(params, lengths, message_digest);

    for (unsigned int i = 0; i < params->wots_len; i++) {
        if (gen_chain(params,
                      key_seed,
                      params->key_seed_bytes,
                      signature + (size_t)i * params->f_output_bytes,
                      secret_key + (size_t)i * params->f_output_bytes,
                      0u,
                      (unsigned int)lengths[i],
                      bitmasks) != 0) {
            ret = -1;
            break;
        }
    }

    free(lengths);
    return ret;
}

int mq_wots_sign_uncompressed(mq_wots_params *params,
                              const unsigned char *public_key,
                              const unsigned char *secret_key,
                              const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                              unsigned char *signature)
{
    int *lengths;
    const unsigned char *bitmasks;
    const unsigned char *coefficients;
    int ret = 0;

    if (params == NULL || public_key == NULL || secret_key == NULL || message_digest == NULL || signature == NULL) {
        return -1;
    }

    bitmasks = public_key;
    coefficients = public_key_uncompressed_coefficients_const(params, public_key);
    if (prepare_mq_coefficients_from_public_key(params, coefficients) != 0) {
        return -1;
    }

    lengths = (int *)calloc(params->wots_len, sizeof(int));
    if (lengths == NULL) {
        return -1;
    }
    chain_lengths(params, lengths, message_digest);

    for (unsigned int i = 0; i < params->wots_len; i++) {
        if (gen_chain(params,
                      NULL,
                      0u,
                      signature + (size_t)i * params->f_output_bytes,
                      secret_key + (size_t)i * params->f_output_bytes,
                      0u,
                      (unsigned int)lengths[i],
                      bitmasks) != 0) {
            ret = -1;
            break;
        }
    }

    free(lengths);
    return ret;
}

int mq_wots_pk_from_sig(mq_wots_params *params,
                        const unsigned char *public_key,
                        const unsigned char *signature,
                        const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                        unsigned char *derived_public_chains)
{
    int *lengths;
    const unsigned char *bitmasks;
    const unsigned char *key_seed;
    int ret = 0;

    if (params == NULL || public_key == NULL || signature == NULL || message_digest == NULL || derived_public_chains == NULL) {
        return -1;
    }

    bitmasks = public_key;
    key_seed = public_key_seed(params, public_key);

    if (prepare_mq_coefficients(params, key_seed) != 0) {
        return -1;
    }

    lengths = (int *)calloc(params->wots_len, sizeof(int));
    if (lengths == NULL) {
        return -1;
    }
    chain_lengths(params, lengths, message_digest);

    for (unsigned int i = 0; i < params->wots_len; i++) {
        unsigned int start = (unsigned int)lengths[i];
        unsigned int steps = params->wots_w - 1u - start;
        if (gen_chain(params,
                      key_seed,
                      params->key_seed_bytes,
                      derived_public_chains + (size_t)i * params->f_output_bytes,
                      signature + (size_t)i * params->f_output_bytes,
                      start,
                      steps,
                      bitmasks) != 0) {
            ret = -1;
            break;
        }
    }

    free(lengths);
    return ret;
}

int mq_wots_pk_from_sig_uncompressed(mq_wots_params *params,
                                     const unsigned char *public_key,
                                     const unsigned char *signature,
                                     const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                                     unsigned char *derived_public_chains)
{
    int *lengths;
    const unsigned char *bitmasks;
    const unsigned char *coefficients;
    int ret = 0;

    if (params == NULL || public_key == NULL || signature == NULL || message_digest == NULL || derived_public_chains == NULL) {
        return -1;
    }

    bitmasks = public_key;
    coefficients = public_key_uncompressed_coefficients_const(params, public_key);

    if (prepare_mq_coefficients_from_public_key(params, coefficients) != 0) {
        return -1;
    }

    lengths = (int *)calloc(params->wots_len, sizeof(int));
    if (lengths == NULL) {
        return -1;
    }
    chain_lengths(params, lengths, message_digest);

    for (unsigned int i = 0; i < params->wots_len; i++) {
        unsigned int start = (unsigned int)lengths[i];
        unsigned int steps = params->wots_w - 1u - start;
        if (gen_chain(params,
                      NULL,
                      0u,
                      derived_public_chains + (size_t)i * params->f_output_bytes,
                      signature + (size_t)i * params->f_output_bytes,
                      start,
                      steps,
                      bitmasks) != 0) {
            ret = -1;
            break;
        }
    }

    free(lengths);
    return ret;
}

int mq_wots_verify(mq_wots_params *params,
                   const unsigned char *public_key,
                   const unsigned char *signature,
                   const unsigned char message_digest[MQ_WOTS_MSG_BYTES])
{
    int ret;
    size_t chain_bytes;
    const unsigned char *public_chains;
    unsigned char *derived;

    if (params == NULL || public_key == NULL || signature == NULL || message_digest == NULL) {
        return -1;
    }

    chain_bytes = (size_t)params->wots_len * params->f_output_bytes;
    public_chains = public_key + public_key_core_offset(params);
    derived = (unsigned char *)malloc(chain_bytes);
    if (derived == NULL) {
        return -1;
    }

    ret = mq_wots_pk_from_sig(params, public_key, signature, message_digest, derived);
    if (ret == 0) {
        ret = (memcmp(public_chains, derived, chain_bytes) == 0) ? 0 : -1;
    }

    free(derived);
    return ret;
}

int mq_wots_verify_uncompressed(mq_wots_params *params,
                                const unsigned char *public_key,
                                const unsigned char *signature,
                                const unsigned char message_digest[MQ_WOTS_MSG_BYTES])
{
    int ret;
    size_t chain_bytes;
    const unsigned char *public_chains;
    unsigned char *derived;

    if (params == NULL || public_key == NULL || signature == NULL || message_digest == NULL) {
        return -1;
    }

    chain_bytes = (size_t)params->wots_len * params->f_output_bytes;
    public_chains = public_key + public_key_uncompressed_core_offset(params);
    derived = (unsigned char *)malloc(chain_bytes);
    if (derived == NULL) {
        return -1;
    }

    ret = mq_wots_pk_from_sig_uncompressed(params, public_key, signature, message_digest, derived);
    if (ret == 0) {
        ret = (memcmp(public_chains, derived, chain_bytes) == 0) ? 0 : -1;
    }

    free(derived);
    return ret;
}
