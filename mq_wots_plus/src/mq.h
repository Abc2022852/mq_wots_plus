#ifndef MQ_WOTSPLUS_MQ_H
#define MQ_WOTSPLUS_MQ_H

void MultiQuad16(unsigned char *y,
                 const unsigned char *trimat,
                 const unsigned char *linitem,
                 const unsigned char *conitem,
                 const unsigned char *x_in_byte,
                 unsigned num_gfele_x);

void MultiQuad2(unsigned char *y,
                const unsigned char *trimat,
                const unsigned char *linitem,
                const unsigned char *conitem,
                const unsigned char *x_in_byte,
                unsigned num_gfele_x);

void MultiQuad4(unsigned char *y,
                const unsigned char *trimat,
                const unsigned char *linitem,
                const unsigned char *conitem,
                const unsigned char *x_in_byte,
                unsigned num_gfele_x);

void MultiQuad256(unsigned char *y,
                  const unsigned char *trimat,
                  const unsigned char *linitem,
                  const unsigned char *conitem,
                  const unsigned char *x_in_byte,
                  unsigned num_gfele_x);

#endif
