
#include "mq.h"
#include <string.h>
#include <stdint.h>
#include <immintrin.h>
#define _MAX_N 256

#define _GFSIZE 16
#define TMPVEC_LEN 128

#define _GFSIZE2 2
#define _GFSIZE4 4
#define _GFSIZE256 256

const unsigned char __gf16_mulbase[128] __attribute__((aligned(32))) = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e, 0x03, 0x01, 0x07, 0x05, 0x0b, 0x09, 0x0f, 0x0d, 0x00, 0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e, 0x03, 0x01, 0x07, 0x05, 0x0b, 0x09, 0x0f, 0x0d,
    0x00, 0x04, 0x08, 0x0c, 0x03, 0x07, 0x0b, 0x0f, 0x06, 0x02, 0x0e, 0x0a, 0x05, 0x01, 0x0d, 0x09, 0x00, 0x04, 0x08, 0x0c, 0x03, 0x07, 0x0b, 0x0f, 0x06, 0x02, 0x0e, 0x0a, 0x05, 0x01, 0x0d, 0x09,
    0x00, 0x08, 0x03, 0x0b, 0x06, 0x0e, 0x05, 0x0d, 0x0c, 0x04, 0x0f, 0x07, 0x0a, 0x02, 0x09, 0x01, 0x00, 0x08, 0x03, 0x0b, 0x06, 0x0e, 0x05, 0x0d, 0x0c, 0x04, 0x0f, 0x07, 0x0a, 0x02, 0x09, 0x01
};

static inline uint8_t gf16v_get_ele(const uint8_t *a, unsigned i) {
    uint8_t r = a[i >> 1];
    return (i & 1) ? (r >> 4) : (r & 0xf);
}






static inline __m256i tbl32_gf16_multab( uint8_t b ) {
    __m256i bx = _mm256_set1_epi16( b & 0xf );
    __m256i b1 = _mm256_srli_epi16( bx, 1 );
    __m256i tab0 = _mm256_load_si256((__m256i const *) (__gf16_mulbase + 32 * 0));
    __m256i tab1 = _mm256_load_si256((__m256i const *) (__gf16_mulbase + 32 * 1));
    __m256i tab2 = _mm256_load_si256((__m256i const *) (__gf16_mulbase + 32 * 2));
    __m256i tab3 = _mm256_load_si256((__m256i const *) (__gf16_mulbase + 32 * 3));

    __m256i mask_1  = _mm256_set1_epi16(1);
    __m256i mask_4  = _mm256_set1_epi16(4);
    __m256i mask_0  = _mm256_setzero_si256(); 

    return ( tab0 & _mm256_cmpgt_epi16( bx & mask_1, mask_0) )
           ^ ( tab1 & _mm256_cmpgt_epi16( b1 & mask_1, mask_0) )
           ^ ( tab2 & _mm256_cmpgt_epi16( bx & mask_4, mask_0) )
           ^ ( tab3 & _mm256_cmpgt_epi16( b1 & mask_4, mask_0) );
}


static inline __m256i linear_transform_8x8_256b( __m256i tab_l, __m256i tab_h, __m256i v, __m256i mask_f ) {
    return _mm256_shuffle_epi8(tab_l, v & mask_f)^_mm256_shuffle_epi8(tab_h, _mm256_srli_epi16(v, 4)&mask_f);
}

static inline __m128i linear_transform_8x8_128b( __m128i tab_l, __m128i tab_h, __m128i v, __m128i mask_f ) {
    return _mm_shuffle_epi8(tab_l, v & mask_f)^_mm_shuffle_epi8(tab_h, _mm_srli_epi16(v, 4)&mask_f);
}

static inline
__m128i _load_xmm( const uint8_t *a, unsigned _num_byte ) {
    uint8_t temp[32] __attribute__((aligned(32)));
    for (unsigned i = 0; i < _num_byte; i++) {
        temp[i] = a[i];
    }
    return _mm_load_si128((__m128i *)temp);
}

static inline
void _store_xmm( uint8_t *a, unsigned _num_byte, __m128i data ) {
    uint8_t temp[32] __attribute__((aligned(32)));
    _mm_store_si128((__m128i *)temp, data);
    for (unsigned i = 0; i < _num_byte; i++) {
        a[i] = temp[i];
    }
}

static inline
void linearmap_8x8_accu_sse( uint8_t *accu_c, const uint8_t *a, __m128i ml, __m128i mh, __m128i mask, unsigned _num_byte ) {
    unsigned n_16 = _num_byte >> 4;
    unsigned rem = _num_byte & 15;
    while ( n_16-- ) {
        __m128i inp = _mm_loadu_si128( (__m128i *)(a) );
        __m128i out = _mm_loadu_si128( (__m128i *)(accu_c) );
        __m128i r0 = linear_transform_8x8_128b( ml, mh, inp, mask );
        r0 ^= out;
        _mm_storeu_si128( (__m128i *)(accu_c), r0 );
        a += 16;
        accu_c += 16;
    }
    if ( rem ) {
        __m128i inp = _load_xmm( a, rem );
        __m128i out = _load_xmm( accu_c, rem );
        __m128i r0 = linear_transform_8x8_128b( ml, mh, inp, mask );
        r0 ^= out;
        _store_xmm( accu_c, rem, r0 );
    }
}


static inline void linearmap_8x8_accu_ymm(uint8_t *accu_c, const uint8_t *a, 
    __m256i ml, __m256i mh, __m256i mask, unsigned _num_byte) {
    unsigned n_32 = _num_byte >> 5;
    unsigned rem = _num_byte & 31;
    while (n_32--) {
        __m256i inp = _mm256_loadu_si256((__m256i *)a);
        __m256i out = _mm256_loadu_si256((__m256i *)accu_c);
        __m256i r0 = out ^ linear_transform_8x8_256b(ml, mh, inp, mask);
        _mm256_storeu_si256((__m256i *)accu_c, r0);
        a += 32;
        accu_c += 32;
    }
    if (rem) {
        linearmap_8x8_accu_sse(accu_c, a, _mm256_castsi256_si128(ml), _mm256_castsi256_si128(mh), _mm256_castsi256_si128(mask), rem);
    }
}


static inline
void linearmap_8x8_sse( uint8_t *a, __m128i ml, __m128i mh, __m128i mask, unsigned _num_byte ) {
    unsigned n_16 = _num_byte >> 4;
    unsigned rem = _num_byte & 15;
    while ( n_16--) {
        __m128i inp = _mm_loadu_si128( (__m128i *)(a) );
        __m128i r0 = linear_transform_8x8_128b( ml, mh, inp, mask );
        _mm_storeu_si128( (__m128i *)(a), r0 );
        a += 16;
    }
    if ( rem ) {
        __m128i inp = _load_xmm( a, rem );
        __m128i r0 = linear_transform_8x8_128b( ml, mh, inp, mask );
        _store_xmm( a, rem, r0 );
    }
}

static inline void linearmap_8x8_ymm(uint8_t *a, __m256i ml, __m256i mh, __m256i mask, unsigned _num_byte) {
    unsigned n_32 = _num_byte >> 5; 
    unsigned rem = _num_byte & 31;  
    while (n_32--) {
        
        __m256i inp = _mm256_loadu_si256((__m256i *)a);            
        __m256i r0 = linear_transform_8x8_256b(ml, mh, inp, mask); 
        _mm256_storeu_si256((__m256i *)a, r0);
        a += 32;
    }
    if (rem) {
        linearmap_8x8_sse(a, _mm256_castsi256_si128(ml), _mm256_castsi256_si128(mh), _mm256_castsi256_si128(mask), rem);
    }
}


static inline void gf16v_mul_scalar_avx2(uint8_t *a, uint8_t gf16_b, unsigned _num_byte) {
    __m256i ml = tbl32_gf16_multab(gf16_b); 
    __m256i mh = _mm256_slli_epi16(ml, 4);         
    __m256i mask = _mm256_set1_epi8(0xf);          
    linearmap_8x8_ymm(a, ml, mh, mask, _num_byte); 
}

static inline void gf16v_madd_multab_avx2(uint8_t *accu_c, const uint8_t *a, const uint8_t *multab, unsigned _num_byte) {
    __m256i ml = _mm256_load_si256((__m256i *)(multab));
    __m256i mh = _mm256_slli_epi16(ml, 4);
    __m256i mask = _mm256_set1_epi8(0xf);

    linearmap_8x8_accu_ymm(accu_c, a, ml, mh, mask, _num_byte);
}

static inline
void gf256v_add_sse( uint8_t *accu_b, const uint8_t *a, unsigned _num_byte ) {
    while ( _num_byte >= 16 ) {
        _mm_storeu_si128( (__m128i *) (accu_b), _mm_loadu_si128((__m128i *)(a))^_mm_loadu_si128((__m128i *)(accu_b)) );
        a += 16;
        accu_b += 16;
        _num_byte -= 16;
    }
    for (unsigned j = 0; j < _num_byte; j++) {
        accu_b[j] ^= a[j];
    }
}

static inline void gf256v_add_avx2(uint8_t *accu_b, const uint8_t *a, unsigned _num_byte) {
    while (_num_byte >= 32) {
        _mm256_storeu_si256((__m256i *)accu_b, _mm256_loadu_si256((__m256i *)a) ^ _mm256_loadu_si256((__m256i *)accu_b));
        accu_b += 32;
        a += 32;
        _num_byte -= 32;
    }
    if (_num_byte) {
        gf256v_add_sse(accu_b, a, _num_byte);
    }
}

static inline void gf256v_set_zero(uint8_t *b, unsigned _num_byte) {
    gf256v_add_avx2(b, b, _num_byte);
}

static inline
void gf16v_madd_avx2( uint8_t *accu_c, const uint8_t *a, uint8_t gf16_b, unsigned _num_byte ) {
    __m256i ml = tbl32_gf16_multab( gf16_b );
    __m256i mh = _mm256_slli_epi16( ml, 4 );
    __m256i mask = _mm256_set1_epi8(0xf);
    linearmap_8x8_accu_ymm( accu_c, a, ml, mh, mask, _num_byte );
}


static void accu_eval_quad_gf16_nonhom(
    unsigned char *accu_res, 
    const unsigned char *trimat,
    const unsigned char *linitem, 
    const unsigned char *conitem,
    const unsigned char *x_in_byte, 
    unsigned num_gfele_x, 
    unsigned vec_len
){
    const unsigned char *_x = x_in_byte;
    unsigned char _xixj[_MAX_N] = {0};

    for (unsigned i = 0; i < num_gfele_x; i++) {
        unsigned i_start = i - (i & 31);
        if ( !_x[i] ) {
            trimat += vec_len * (num_gfele_x - i);
            linitem += vec_len ;
            continue;
        }

        for (unsigned j = i; j < num_gfele_x; j++) {
            _xixj[j] = _x[j];
        }
        gf16v_mul_scalar_avx2( _xixj + i_start, _x[i], num_gfele_x - i_start );


        
        for (unsigned j = i; j < num_gfele_x; j++) {
            unsigned idx = _xixj[j];
            gf256v_add_avx2( accu_res + TMPVEC_LEN * idx, trimat, vec_len );
            trimat += vec_len;
        }

        unsigned idx = _x[i];
        gf256v_add_avx2( accu_res + TMPVEC_LEN * idx, trimat, vec_len );
        linitem += vec_len;

    }
    gf256v_add_avx2( accu_res + TMPVEC_LEN, conitem, vec_len );
}


static
void madd_reduce_gf16( unsigned char *y, const unsigned char *tmp_res, unsigned vec_len ) {
    unsigned char tmp[TMPVEC_LEN];
    int accu_bit = 1;

    gf256v_set_zero( y, vec_len );
    
    for (int i = 1; i < _GFSIZE; i += 2) {
        gf256v_add_avx2( y, tmp_res + TMPVEC_LEN * i, vec_len );
    }
    
    accu_bit = 1 << 1; 
    gf256v_set_zero( tmp, vec_len );
    for (int i = accu_bit; i < _GFSIZE; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_res + TMPVEC_LEN * (i + j), vec_len );
        }
    }
    gf16v_madd_avx2( y, tmp, accu_bit,  vec_len );

    
    accu_bit = 1 << 2; 
    gf256v_set_zero( tmp, vec_len );
    for (int i = accu_bit; i < _GFSIZE; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_res + TMPVEC_LEN * (i + j), vec_len );
        }
    }
    gf16v_madd_avx2( y, tmp, accu_bit,  vec_len );

    
    accu_bit = 1 << 3; 
    gf256v_set_zero( tmp, vec_len );
    for (int i = accu_bit; i < _GFSIZE; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_res + TMPVEC_LEN * (i + j), vec_len );
        }
    }
    gf16v_madd_avx2( y, tmp, accu_bit,  vec_len );
}




void MultiQuad16( unsigned char *y,
    const unsigned char *trimat, 
    const unsigned char *linitem, 
    const unsigned char *conitem, 
    const unsigned char *x_in_byte,
    unsigned num_gfele_x){
    
    unsigned char _x[_MAX_N];
    for (unsigned i = 0; i < num_gfele_x; i++) {
        _x[i] = gf16v_get_ele( x_in_byte, i );
    }
    
    unsigned char tmp[ TMPVEC_LEN * _GFSIZE ] = {0};
    accu_eval_quad_gf16_nonhom( tmp, trimat, linitem, conitem, _x, num_gfele_x,  num_gfele_x >> 1);
    madd_reduce_gf16( y, tmp, num_gfele_x >> 1);
}





static inline __m128i linear_transform_8x8_128b_gf2(__m128i v, __m128i mask_f ) {
    return _mm_and_si128(v, mask_f);
}

static inline __m256i linear_transform_8x8_256b_gf2( __m256i v, __m256i mask_f ) {
    return _mm256_and_si256( v, mask_f);
}


static inline
void linearmap_8x8_sse_gf2( uint8_t *a, __m128i mask, unsigned _num_byte ) {
    unsigned n_16 = _num_byte >> 4;
    unsigned rem = _num_byte & 15;
    while ( n_16--) {
        __m128i inp = _mm_loadu_si128( (__m128i *)(a) );
        __m128i r0 = linear_transform_8x8_128b_gf2( inp, mask );
        _mm_storeu_si128( (__m128i *)(a), r0 );
        a += 16;
    }
    if ( rem ) {
        __m128i inp = _load_xmm( a, rem );
        __m128i r0 = linear_transform_8x8_128b_gf2( inp, mask );
        _store_xmm( a, rem, r0 );
    }
}


static inline
void linearmap_8x8_ymm_gf2( uint8_t *a, __m256i mask, unsigned _num_byte ) {
    unsigned n_32 = _num_byte >> 5;
    unsigned rem = _num_byte & 31;
    while (n_32--) {
        __m256i inp = _mm256_loadu_si256( (__m256i *)a );
        __m256i r0 = linear_transform_8x8_256b_gf2( inp, mask );
        _mm256_storeu_si256( (__m256i *)a, r0 );
        a += 32;
    }
    if ( rem ) {
        linearmap_8x8_sse_gf2( a, _mm256_castsi256_si128(mask), rem );
    }
}

static inline
void gf2v_mul_scalar1_avx2( uint8_t *a, unsigned _num_byte ) {
    __m256i mask = _mm256_set1_epi8((uint8_t)0xff);
    linearmap_8x8_ymm_gf2( a, mask, _num_byte );
}


static inline uint8_t gf2v_get_ele(const uint8_t *a, unsigned i) {
    const uint8_t byte = a[i >> 3]; 
    const unsigned shift = 7 - (i & 7); 
    return (byte >> shift) & 0x01;
}


static
void accu_eval_quad_gf2_nonhom( unsigned char *accu_res, const unsigned char *trimat,
                                const unsigned char *linitem, const unsigned char *conitem,
                                const unsigned char *x_in_byte, unsigned num_gfele_x,
                                unsigned vec_len ) {
    const unsigned char *_x = x_in_byte;
    unsigned char _xixj[_MAX_N] = {0};

    for (unsigned i = 0; i < num_gfele_x; i++) {

        #if defined( _BLAS_AVX2_ )
        unsigned i_start = i - (i & 31);
        #elif defined( _BLAS_SSE_ )||defined( _BLAS_NEON_ )
        unsigned i_start = i - (i & 15);
        #elif defined( _BLAS_UINT64_ )
        unsigned i_start = i - (i & 7);
        #else
        unsigned i_start = i - (i & 3);
        #endif
        if ( !_x[i] ) {
            trimat += vec_len * (num_gfele_x - i);
            linitem += vec_len ;
            continue;
        }

        for (unsigned j = i; j < num_gfele_x; j++) {
            _xixj[j] = _x[j];
        }
        gf2v_mul_scalar1_avx2( _xixj + i_start,  num_gfele_x - i_start );
        
        for (unsigned j = i; j < num_gfele_x; j++) {
            unsigned idx = _xixj[j];
            #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
            gf256v_add( accu_res + TMPVEC_LEN * idx, trimat, vec_len );
            #else
            if (idx) {
                gf256v_add_avx2( accu_res + TMPVEC_LEN * idx, trimat, vec_len );
            }
            #endif
            trimat += vec_len;
        }

        unsigned idx = _x[i];
        #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
        gf256v_add( accu_res + TMPVEC_LEN * idx, linitem, vec_len );
        #else
        if (idx) {
            gf256v_add_avx2( accu_res + TMPVEC_LEN * idx, linitem, vec_len );
        }
        #endif
        linitem += vec_len;
    }


    #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
    gf256v_add( accu_res + TMPVEC_LEN, conitem, vec_len );
    #else
    gf256v_add_avx2( accu_res + TMPVEC_LEN, conitem, vec_len );
    #endif
}

static
void madd_reduce_gf2( unsigned char *y, const unsigned char *tmp_res, unsigned vec_len ) {
    gf256v_set_zero( y, vec_len );
    gf256v_add_avx2( y, tmp_res + TMPVEC_LEN, vec_len );
}


void MultiQuad2( unsigned char *y,
                   const unsigned char *trimat,
                   const unsigned char *linitem,
                   const unsigned char *conitem,
                   const unsigned char *x_in_byte,
                   unsigned num_gfele_x) {

    unsigned char _x[_MAX_N] = {0};
    for (unsigned i = 0; i < num_gfele_x; i++) {
        _x[i] = gf2v_get_ele( x_in_byte, i );
    }
    unsigned char tmp[ TMPVEC_LEN * _GFSIZE2 ] = {0};

    accu_eval_quad_gf2_nonhom( tmp, trimat, linitem, conitem, _x, num_gfele_x,  num_gfele_x >> 3);
    madd_reduce_gf2( y, tmp, num_gfele_x >> 3);


}







const unsigned char __gf4_mulbase[64] __attribute__((aligned(32))) = {
    0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x02, 0x03,
    0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x02, 0x03, 0x01
};


static inline __m256i tbl32_gf4_multab( uint8_t b ) {
    
    __m256i bx = _mm256_set1_epi16( b & 0x3 );
    __m256i b1 = _mm256_srli_epi16( bx, 1 );
    __m256i tab0 = _mm256_load_si256((__m256i const *) (__gf4_mulbase + 32 * 0));
    __m256i tab1 = _mm256_load_si256((__m256i const *) (__gf4_mulbase + 32 * 1));

    __m256i mask_1  = _mm256_set1_epi16(1);
    __m256i mask_0  = _mm256_setzero_si256(); 

    return ( tab0 & _mm256_cmpgt_epi16( bx & mask_1, mask_0) )
           ^ ( tab1 & _mm256_cmpgt_epi16( b1 & mask_1, mask_0) );

}




static inline __m128i linear_transform_8x8_128b4( __m128i tab_0, __m128i tab_1, __m128i tab_2, __m128i tab_3, __m128i v, __m128i mask_f ) {
    return _mm_shuffle_epi8(tab_0, v & mask_f)^_mm_shuffle_epi8(tab_1, _mm_srli_epi16(v, 2)&mask_f)^_mm_shuffle_epi8(tab_2, _mm_srli_epi16(v, 4)&mask_f)^_mm_shuffle_epi8(tab_3, _mm_srli_epi16(v, 6)&mask_f);
}


static inline
void linearmap_8x8_sse4( uint8_t *a, __m128i m0, __m128i m1, __m128i m2, __m128i m3, __m128i mask, unsigned _num_byte ) {
    unsigned n_16 = _num_byte >> 4;
    unsigned rem = _num_byte & 15;
    while ( n_16--) {
        __m128i inp = _mm_loadu_si128( (__m128i *)(a) );
        __m128i r0 = linear_transform_8x8_128b4( m0, m1, m2, m3, inp, mask );
        _mm_storeu_si128( (__m128i *)(a), r0 );
        a += 16;
    }
    if ( rem ) {
        __m128i inp = _load_xmm( a, rem );
        __m128i r0 = linear_transform_8x8_128b4( m0, m1, m2, m3, inp, mask );
        _store_xmm( a, rem, r0 );
    }
}


static inline
void linearmap_8x8_accu_sse4( uint8_t *accu_c, const uint8_t *a, __m128i m0, __m128i m1, __m128i m2, __m128i m3, __m128i mask, unsigned _num_byte ) {
    unsigned n_16 = _num_byte >> 4;
    unsigned rem = _num_byte & 15;
    while ( n_16-- ) {
        __m128i inp = _mm_loadu_si128( (__m128i *)(a) );
        __m128i out = _mm_loadu_si128( (__m128i *)(accu_c) );
        __m128i r0 = linear_transform_8x8_128b4( m0, m1, m2, m3, inp, mask );
        r0 ^= out;
        _mm_storeu_si128( (__m128i *)(accu_c), r0 );
        a += 16;
        accu_c += 16;
    }
    if ( rem ) {
        __m128i inp = _load_xmm( a, rem );
        __m128i out = _load_xmm( accu_c, rem );
        __m128i r0 = linear_transform_8x8_128b4( m0, m1, m2, m3, inp, mask );
        r0 ^= out;
        _store_xmm( accu_c, rem, r0 );
    }
}

static inline __m256i linear_transform_8x8_256b4( __m256i tab_0, __m256i tab_1, __m256i tab_2, __m256i tab_3, __m256i v, __m256i mask_f ) {
    return _mm256_shuffle_epi8(tab_0, v & mask_f)^_mm256_shuffle_epi8(tab_1, _mm256_srli_epi16(v, 2)&mask_f)^_mm256_shuffle_epi8(tab_2, _mm256_srli_epi16(v, 4)&mask_f)^_mm256_shuffle_epi8(tab_3, _mm256_srli_epi16(v, 6)&mask_f);
}




static inline void linearmap_8x8_ymm4(uint8_t *a, __m256i m0, __m256i m1, __m256i m2, __m256i m3, __m256i mask, unsigned _num_byte) {
    unsigned n_32 = _num_byte >> 5; 
    unsigned rem = _num_byte & 31;  
    while (n_32--) {
        __m256i inp = _mm256_loadu_si256((__m256i *)a);            
        __m256i r0 = linear_transform_8x8_256b4(m0, m1, m2, m3, inp, mask); 
        _mm256_storeu_si256((__m256i *)a, r0);
        a += 32;
    }
    if (rem) {
        linearmap_8x8_sse4(a, _mm256_castsi256_si128(m0), _mm256_castsi256_si128(m1), _mm256_castsi256_si128(m2), _mm256_castsi256_si128(m3), _mm256_castsi256_si128(mask), rem);
    }
}


static inline void linearmap_8x8_accu_ymm4(uint8_t *accu_c, const uint8_t *a, __m256i m0, __m256i m1, __m256i m2, __m256i m3, __m256i mask, unsigned _num_byte) {
    unsigned n_32 = _num_byte >> 5;
    unsigned rem = _num_byte & 31;
    while (n_32--) {
        __m256i inp = _mm256_loadu_si256((__m256i *)a);
        __m256i out = _mm256_loadu_si256((__m256i *)accu_c);
        __m256i r0 = out ^ linear_transform_8x8_256b4(m0, m1, m2, m3, inp, mask);
        _mm256_storeu_si256((__m256i *)accu_c, r0);
        a += 32;
        accu_c += 32;
    }
    if (rem) {
        linearmap_8x8_accu_sse4(accu_c, a, _mm256_castsi256_si128(m0), _mm256_castsi256_si128(m1), _mm256_castsi256_si128(m2), _mm256_castsi256_si128(m3), _mm256_castsi256_si128(mask), rem);
    }
}


static inline void gf4v_mul_scalar_avx2(uint8_t *a, uint8_t gf4_b, unsigned _num_byte) {
    
    __m256i m0 = tbl32_gf4_multab(gf4_b); 
    __m256i m1 = _mm256_slli_epi16(m0, 2); 
    __m256i m2 = _mm256_slli_epi16(m1, 2); 
    __m256i m3 = _mm256_slli_epi16(m2, 2); 

    __m256i mask = _mm256_set1_epi8(0x3); 
    linearmap_8x8_ymm4(a, m0, m1, m2, m3, mask, _num_byte);
}





static inline void gf4v_madd_avx2(uint8_t *accu_c, const uint8_t *a, uint8_t gf4_b, unsigned _num_byte) {
    __m256i m0 = tbl32_gf4_multab(gf4_b);
    __m256i m1 = _mm256_slli_epi16(m0, 2);
    __m256i m2 = _mm256_slli_epi16(m1, 2);
    __m256i m3 = _mm256_slli_epi16(m2, 2);
    __m256i mask = _mm256_set1_epi8(0x3);
    linearmap_8x8_accu_ymm4(accu_c, a, m0, m1, m2, m3, mask, _num_byte);
}





static
void accu_eval_quad_gf4_nonhom( unsigned char *accu_res, const unsigned char *trimat,
                                const unsigned char *linitem, const unsigned char *conitem,
                                const unsigned char *x_in_byte, unsigned num_gfele_x,
                                unsigned vec_len ) {
    const unsigned char *_x = x_in_byte;
    unsigned char _xixj[_MAX_N] = {0};

    for (unsigned i = 0; i < num_gfele_x; i++) {

        #if defined( _BLAS_AVX2_ )
        unsigned i_start = i - (i & 31);
        #elif defined( _BLAS_SSE_ )||defined( _BLAS_NEON_ )
        unsigned i_start = i - (i & 15);
        #elif defined( _BLAS_UINT64_ )
        unsigned i_start = i - (i & 7);
        #else
        unsigned i_start = i - (i & 3);
        #endif
        if ( !_x[i] ) {
            trimat += vec_len * (num_gfele_x - i);
            linitem += vec_len ;
            continue;
        }

        for (unsigned j = i; j < num_gfele_x; j++) {
            _xixj[j] = _x[j];
        }
        gf4v_mul_scalar_avx2( _xixj + i_start, _x[i], num_gfele_x - i_start );
        for (unsigned j = i; j < num_gfele_x; j++) {
            unsigned idx = _xixj[j];
            #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
            gf256v_add( accu_res + TMPVEC_LEN * idx, trimat, vec_len );
            #else
            if (idx) {
                gf256v_add_avx2( accu_res + TMPVEC_LEN * idx, trimat, vec_len );
            }
            #endif
            trimat += vec_len;
        }

        unsigned idx = _x[i];
        #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
        gf256v_add( accu_res + TMPVEC_LEN * idx, linitem, vec_len );
        #else
        if (idx) {
            gf256v_add_avx2( accu_res + TMPVEC_LEN * idx, linitem, vec_len );
        }
        #endif
        linitem += vec_len;

    }
    #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
    gf256v_add( accu_res + TMPVEC_LEN, conitem, vec_len );
    #else
    gf256v_add_avx2( accu_res + TMPVEC_LEN, conitem, vec_len );
    #endif
}



static
void madd_reduce_gf4( unsigned char *y, const unsigned char *tmp_res, unsigned vec_len ) {
    unsigned char tmp[TMPVEC_LEN];
    int accu_bit = 1;

    gf256v_set_zero( y, vec_len );
    
    for (int i = 1; i < 4; i += 2) {
        gf256v_add_avx2( y, tmp_res + TMPVEC_LEN * i, vec_len );
    }
    
    accu_bit = 1 << 1; 
    gf256v_set_zero( tmp, vec_len );
    for (int i = accu_bit; i < 4; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_res + TMPVEC_LEN * (i + j), vec_len );
        }
    }
    gf4v_madd_avx2( y, tmp, accu_bit,  vec_len );

}

static inline uint8_t gf4v_get_ele(const uint8_t *a, unsigned i) {
    
    const uint8_t byte = a[i >> 2]; 
    const unsigned shift = 6 - ((i & 3) << 1); 
    return (byte >> shift) & 0x03;
}




void MultiQuad4( unsigned char *y,
                   const unsigned char *trimat,
                   const unsigned char *linitem,
                   const unsigned char *conitem,
                   const unsigned char *x_in_byte,
                   unsigned num_gfele_x) {

    unsigned char _x[_MAX_N] = {0};
    for (unsigned i = 0; i < num_gfele_x; i++) {
        _x[i] = gf4v_get_ele( x_in_byte, i );
    }
    unsigned char tmp[ TMPVEC_LEN * _GFSIZE4 ] = {0};
    accu_eval_quad_gf4_nonhom( tmp, trimat, linitem, conitem, _x, num_gfele_x,  num_gfele_x >> 2);
    madd_reduce_gf4( y, tmp, num_gfele_x >> 2);
}




const unsigned char __gf256_mulbase[256] __attribute__((aligned(32))) = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xa0, 0xb0, 0xc0, 0xd0, 0xe0, 0xf0,
    0x00, 0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e, 0x10, 0x12, 0x14, 0x16, 0x18, 0x1a, 0x1c, 0x1e, 0x00, 0x20, 0x40, 0x60, 0x80, 0xa0, 0xc0, 0xe0, 0x1b, 0x3b, 0x5b, 0x7b, 0x9b, 0xbb, 0xdb, 0xfb,
    0x00, 0x04, 0x08, 0x0c, 0x10, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x00, 0x40, 0x80, 0xc0, 0x1b, 0x5b, 0x9b, 0xdb, 0x36, 0x76, 0xb6, 0xf6, 0x2d, 0x6d, 0xad, 0xed,
    0x00, 0x08, 0x10, 0x18, 0x20, 0x28, 0x30, 0x38, 0x40, 0x48, 0x50, 0x58, 0x60, 0x68, 0x70, 0x78, 0x00, 0x80, 0x1b, 0x9b, 0x36, 0xb6, 0x2d, 0xad, 0x6c, 0xec, 0x77, 0xf7, 0x5a, 0xda, 0x41, 0xc1,
    0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xa0, 0xb0, 0xc0, 0xd0, 0xe0, 0xf0, 0x00, 0x1b, 0x36, 0x2d, 0x6c, 0x77, 0x5a, 0x41, 0xd8, 0xc3, 0xee, 0xf5, 0xb4, 0xaf, 0x82, 0x99,
    0x00, 0x20, 0x40, 0x60, 0x80, 0xa0, 0xc0, 0xe0, 0x1b, 0x3b, 0x5b, 0x7b, 0x9b, 0xbb, 0xdb, 0xfb, 0x00, 0x36, 0x6c, 0x5a, 0xd8, 0xee, 0xb4, 0x82, 0xab, 0x9d, 0xc7, 0xf1, 0x73, 0x45, 0x1f, 0x29,
    0x00, 0x40, 0x80, 0xc0, 0x1b, 0x5b, 0x9b, 0xdb, 0x36, 0x76, 0xb6, 0xf6, 0x2d, 0x6d, 0xad, 0xed, 0x00, 0x6c, 0xd8, 0xb4, 0xab, 0xc7, 0x73, 0x1f, 0x4d, 0x21, 0x95, 0xf9, 0xe6, 0x8a, 0x3e, 0x52,
    0x00, 0x80, 0x1b, 0x9b, 0x36, 0xb6, 0x2d, 0xad, 0x6c, 0xec, 0x77, 0xf7, 0x5a, 0xda, 0x41, 0xc1, 0x00, 0xd8, 0xab, 0x73, 0x4d, 0x95, 0xe6, 0x3e, 0x9a, 0x42, 0x31, 0xe9, 0xd7, 0x0f, 0x7c, 0xa4
};


static inline __m256i tbl32_gf256_multab( uint8_t b ) {
    __m256i bx = _mm256_set1_epi16( b );
    __m256i b1 = _mm256_srli_epi16( bx, 1 );

    __m256i tab0 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 0));
    __m256i tab1 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 1));
    __m256i tab2 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 2));
    __m256i tab3 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 3));
    __m256i tab4 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 4));
    __m256i tab5 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 5));
    __m256i tab6 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 6));
    __m256i tab7 = _mm256_load_si256((__m256i const *) (__gf256_mulbase + 32 * 7));

    __m256i mask_1  = _mm256_set1_epi16(1);
    __m256i mask_4  = _mm256_set1_epi16(4);
    __m256i mask_16 = _mm256_set1_epi16(16);
    __m256i mask_64 = _mm256_set1_epi16(64);
    __m256i mask_0  = _mm256_setzero_si256();

    return ( tab0 & _mm256_cmpgt_epi16( bx & mask_1, mask_0) )
           ^ ( tab1 & _mm256_cmpgt_epi16( b1 & mask_1, mask_0) )
           ^ ( tab2 & _mm256_cmpgt_epi16( bx & mask_4, mask_0) )
           ^ ( tab3 & _mm256_cmpgt_epi16( b1 & mask_4, mask_0) )
           ^ ( tab4 & _mm256_cmpgt_epi16( bx & mask_16, mask_0) )
           ^ ( tab5 & _mm256_cmpgt_epi16( b1 & mask_16, mask_0) )
           ^ ( tab6 & _mm256_cmpgt_epi16( bx & mask_64, mask_0) )
           ^ ( tab7 & _mm256_cmpgt_epi16( b1 & mask_64, mask_0) );
}



static inline uint8_t gf256v_get_ele(const uint8_t *a, unsigned i) {
    return a[i];
}





static inline
void gf256v_mul_scalar_avx2( uint8_t *a, uint8_t _b, unsigned _num_byte ) {
    __m256i m_tab = tbl32_gf256_multab( _b );
    __m256i ml = _mm256_permute2x128_si256( m_tab, m_tab, 0 );
    __m256i mh = _mm256_permute2x128_si256( m_tab, m_tab, 0x11 );
    __m256i mask = _mm256_set1_epi8(0xf);

    linearmap_8x8_ymm( a, ml, mh, mask, _num_byte );
}




static inline
void gf256v_madd_avx2( uint8_t *accu_c, const uint8_t *a, uint8_t _b, unsigned _num_byte ) {
    __m256i m_tab = tbl32_gf256_multab( _b );
    __m256i ml = _mm256_permute2x128_si256( m_tab, m_tab, 0 );
    __m256i mh = _mm256_permute2x128_si256( m_tab, m_tab, 0x11 );
    __m256i mask = _mm256_set1_epi8(0xf);

    linearmap_8x8_accu_ymm( accu_c, a, ml, mh, mask, _num_byte );
}







static
void accu_eval_quad_gf256_nonhom( unsigned char *accu_low, unsigned char *accu_high,
                                  const unsigned char *trimat,
                                  const unsigned char *linitem, const unsigned char *conitem,
                                  const unsigned char *x_in_byte, unsigned num_gfele_x,
                                  unsigned vec_len ) {

    const unsigned char *_x = x_in_byte;
    unsigned char _xixj[_MAX_N];


    #if defined( _BLAS_AVX2_ )
    unsigned tmpvec_len = ((vec_len + 31) >> 5) << 5;
    #elif defined( _BLAS_SSE_ )||defined( _BLAS_NEON_ )
    unsigned tmpvec_len = ((vec_len + 15) >> 4) << 4;
    #elif defined( _BLAS_UINT64_ )
    unsigned tmpvec_len = ((vec_len + 7) >> 3) << 3;
    #else
    unsigned tmpvec_len = ((vec_len + 3) >> 2) << 2;
    #endif


    for (unsigned i = 0; i < num_gfele_x; i++) {
        #if defined( _BLAS_AVX2_ )
        unsigned i_start = i - (i & 31);
        #elif defined( _BLAS_SSE_ )||defined( _BLAS_NEON_ )
        unsigned i_start = i - (i & 15);
        #elif defined( _BLAS_UINT64_ )
        unsigned i_start = i - (i & 7);
        #else
        unsigned i_start = i - (i & 3);
        #endif
        for (unsigned j = i; j < num_gfele_x; j++) {
            _xixj[j] = _x[j];
        }
        gf256v_mul_scalar_avx2( _xixj + i_start, _x[i], num_gfele_x - i_start );
        unsigned j = i;
        for (; j + 3 < num_gfele_x; j += 4) {
            unsigned idx0 = _xixj[j];
            gf256v_add_avx2( accu_low  + TMPVEC_LEN * (idx0 & 0xf), trimat, tmpvec_len );
            gf256v_add_avx2( accu_high + TMPVEC_LEN * (idx0 >> 4), trimat, tmpvec_len );

            unsigned idx1 = _xixj[j + 1];
            gf256v_add_avx2( accu_low  + TMPVEC_LEN * (idx1 & 0xf), trimat + vec_len, tmpvec_len );
            gf256v_add_avx2( accu_high + TMPVEC_LEN * (idx1 >> 4), trimat + vec_len, tmpvec_len );

            unsigned idx2 = _xixj[j + 2];
            gf256v_add_avx2( accu_low  + TMPVEC_LEN * (idx2 & 0xf), trimat + 2 * vec_len, tmpvec_len );
            gf256v_add_avx2( accu_high + TMPVEC_LEN * (idx2 >> 4), trimat + 2 * vec_len, tmpvec_len );

            unsigned idx3 = _xixj[j + 3];
            gf256v_add_avx2( accu_low  + TMPVEC_LEN * (idx3 & 0xf), trimat + 3 * vec_len, tmpvec_len );
            gf256v_add_avx2( accu_high + TMPVEC_LEN * (idx3 >> 4), trimat + 3 * vec_len, tmpvec_len );
            trimat += vec_len * 4;
        }
        for (; j < num_gfele_x; j++) {
            unsigned idx = _xixj[j];
            gf256v_add_avx2( accu_low  + TMPVEC_LEN * (idx & 0xf), trimat, tmpvec_len );
            gf256v_add_avx2( accu_high  + TMPVEC_LEN * (idx >> 4), trimat, tmpvec_len );
            trimat += vec_len;
        }


        unsigned idx = _x[i];
        #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
        gf256v_add_avx2( accu_low  + TMPVEC_LEN *  (idx & 0xf), linitem, vec_len );
        gf256v_add_avx2( accu_high  + TMPVEC_LEN * (idx >> 4), linitem, vec_len );
        #else
        if (idx) {
            gf256v_add_avx2( accu_low  + TMPVEC_LEN *  (idx & 0xf), linitem, vec_len );
            gf256v_add_avx2( accu_high  + TMPVEC_LEN * (idx >> 4), linitem, vec_len );
        }
        #endif
        linitem += vec_len;
    }


    #if defined(_BLAS_AVX2_ ) || defined( _BLAS_NEON_ )
    gf256v_add_avx2( accu_low   + TMPVEC_LEN, conitem, vec_len );
    gf256v_add_avx2( accu_high, linitem, vec_len );
    #else
    gf256v_add_avx2( accu_low   + TMPVEC_LEN, conitem, vec_len );
    gf256v_add_avx2( accu_high, conitem, vec_len );  
    #endif
}


static
void madd_reduce_gf256( unsigned char *y, const unsigned char *tmp_low, const unsigned char *tmp_high, unsigned vec_len ) {
    unsigned char tmp[TMPVEC_LEN];

    int accu_bit = 1;

    #if defined( _BLAS_AVX2_ )
    unsigned tmpvec_len = ((vec_len + 31) >> 5) << 5;
    #elif defined( _BLAS_SSE_ )||defined( _BLAS_NEON_ )
    unsigned tmpvec_len = ((vec_len + 15) >> 4) << 4;
    #elif defined( _BLAS_UINT64_ )
    unsigned tmpvec_len = ((vec_len + 7) >> 3) << 3;
    #else
    unsigned tmpvec_len = ((vec_len + 3) >> 2) << 2;
    #endif
    unsigned char tmp_y[TMPVEC_LEN * 4];

    gf256v_set_zero( tmp_y, tmpvec_len );
    
    for (int i = 1; i < 16; i += 2) {
        gf256v_add_avx2( tmp_y, tmp_low + TMPVEC_LEN * i, tmpvec_len );
    }
    
    accu_bit = 1 << 1; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = accu_bit; i < 16; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_low + TMPVEC_LEN * (i + j), tmpvec_len );
        }
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit, tmpvec_len );

    
    accu_bit = 1 << 2; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = accu_bit; i < 16; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_low + TMPVEC_LEN * (i + j), tmpvec_len );
        }
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit, tmpvec_len );

    
    accu_bit = 1 << 3; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = accu_bit; i < 16; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_low + TMPVEC_LEN * (i + j), tmpvec_len );
        }
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit, tmpvec_len );
    accu_bit = 1; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = 1; i < 16; i += 2) {
        gf256v_add_avx2( tmp, tmp_high + TMPVEC_LEN * (i), tmpvec_len );
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit << 4, tmpvec_len );

    accu_bit = 1 << 1; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = accu_bit; i < 16; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_high + TMPVEC_LEN * (i + j), tmpvec_len );
        }
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit << 4, tmpvec_len );

    accu_bit = 1 << 2; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = accu_bit; i < 16; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_high + TMPVEC_LEN * (i + j), tmpvec_len );
        }
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit << 4, tmpvec_len );

    accu_bit = 1 << 3; 
    gf256v_set_zero( tmp, tmpvec_len );
    for (int i = accu_bit; i < 16; i += accu_bit * 2) {
        for (int j = 0; j < accu_bit; j++) {
            gf256v_add_avx2( tmp, tmp_high + TMPVEC_LEN * (i + j), tmpvec_len );
        }
    }
    gf256v_madd_avx2( tmp_y, tmp, accu_bit << 4, tmpvec_len );

    memcpy( y, tmp_y, vec_len );
}



void MultiQuad256( unsigned char *y,
                     const unsigned char *trimat,
                     const unsigned char *linitem,
                     const unsigned char *conitem,
                     const unsigned char *x_in_byte,
                     unsigned num_gfele_x) {


    unsigned char _x[_MAX_N] = {0};
    for (unsigned i = 0; i < num_gfele_x; i++) {
        _x[i] = gf256v_get_ele( x_in_byte, i );
    }

    unsigned char tmp_l[TMPVEC_LEN * 16] = {0};
    unsigned char tmp_h[TMPVEC_LEN * 16] = {0};

    accu_eval_quad_gf256_nonhom( tmp_l, tmp_h, trimat, linitem, conitem, _x, num_gfele_x,  num_gfele_x );
    madd_reduce_gf256( y, tmp_l, tmp_h, num_gfele_x );

}



