#include "prng.h"

#include "aes128_4r_ffs.h"

#include <stdint.h>
#include <string.h>

static uint32_t br_swap32(uint32_t x)
{
    x = ((x & (uint32_t)0x00ff00ffu) << 8) | ((x >> 8) & (uint32_t)0x00ff00ffu);
    return (x << 16) | (x >> 16);
}

int prng_set_publicinputs(prng_publicinputs_t *ctx, const unsigned char seed[AES128CTR_KEYLEN])
{
    if (ctx == NULL || seed == NULL) {
        return -1;
    }
    ctx->used = RNG_OUTPUTLEN;
    ctx->ctr = 0;
    aes128_4r_keyschedule_ffs_lut(ctx->key, seed);
    return 0;
}

static int aes128ctr_publicinputs(unsigned char *out,
                                  unsigned nblocks,
                                  const unsigned char nonce[AES128CTR_NONCELEN],
                                  uint32_t ctr,
                                  const prng_publicinputs_t *ctx)
{
    uint32_t ptext0[4];
    uint32_t ptext1[4];
    unsigned char *p0 = (unsigned char *)ptext0;
    unsigned char *p1 = (unsigned char *)ptext1;

    memcpy(p0, nonce, AES128CTR_NONCELEN);
    memcpy(p1, nonce, AES128CTR_NONCELEN);

    while (nblocks-- > 0) {
        uint32_t c0 = ctr;
        uint32_t c1 = ctr + 1;
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
        ptext0[3] = c0;
        ptext1[3] = c1;
#else
        ptext0[3] = br_swap32(c0);
        ptext1[3] = br_swap32(c1);
#endif
        aes128_4r_encrypt_ffs(out, out + 16, p0, p1, ctx->key);
        out += 32;

        uint32_t c2 = ctr + 2;
        uint32_t c3 = ctr + 3;
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
        ptext0[3] = c2;
        ptext1[3] = c3;
#else
        ptext0[3] = br_swap32(c2);
        ptext1[3] = br_swap32(c3);
#endif
        aes128_4r_encrypt_ffs(out, out + 16, p0, p1, ctx->key);
        out += 32;
        ctr += 4;
    }

    return 0;
}

int prng_gen_publicinputs(prng_publicinputs_t *ctx, unsigned char *out, size_t outlen)
{
    unsigned char nonce[AES128CTR_NONCELEN] = {0};
    size_t remaining = outlen;

    if (ctx == NULL || (out == NULL && outlen != 0)) {
        return -1;
    }

    if (ctx->used < RNG_OUTPUTLEN) {
        size_t ready = RNG_OUTPUTLEN - ctx->used;
        if (remaining < ready) {
            ready = remaining;
        }
        memcpy(out, &ctx->buf[ctx->used], ready);
        ctx->used += (unsigned)ready;
        remaining -= ready;
        out += ready;
    }

    if (remaining >= RNG_OUTPUTLEN) {
        unsigned nblocks = (unsigned)(remaining / RNG_OUTPUTLEN);
        aes128ctr_publicinputs(out, nblocks, nonce, ctx->ctr, ctx);
        ctx->ctr += (RNG_OUTPUTLEN / AES128_BLOCKSIZE) * nblocks;
        remaining -= (size_t)nblocks * RNG_OUTPUTLEN;
        out += (size_t)nblocks * RNG_OUTPUTLEN;
    }

    if (remaining > 0) {
        aes128ctr_publicinputs(ctx->buf, 1, nonce, ctx->ctr, ctx);
        ctx->ctr += (RNG_OUTPUTLEN / AES128_BLOCKSIZE);
        memcpy(out, ctx->buf, remaining);
        ctx->used = (unsigned)remaining;
    }

    return (int)outlen;
}
