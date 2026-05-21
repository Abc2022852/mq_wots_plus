#ifndef MQ_WOTSPLUS_PRNG_H
#define MQ_WOTSPLUS_PRNG_H

#include <stdint.h>
#include <stddef.h>

#define AES128CTR_KEYLEN 16
#define AES128CTR_NONCELEN 16
#define AES128_BLOCKSIZE 16
#define RNG_OUTPUTLEN 64

typedef struct {
    unsigned used;
    uint32_t ctr;
    unsigned char buf[RNG_OUTPUTLEN];
    uint32_t key[40];
} prng_publicinputs_t;

int prng_set_publicinputs(prng_publicinputs_t *ctx, const unsigned char seed[AES128CTR_KEYLEN]);
int prng_gen_publicinputs(prng_publicinputs_t *ctx, unsigned char *out, size_t outlen);

#endif
