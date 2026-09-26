#ifndef LZ77_H
# define LZ77_H

# include <stddef.h>
# include <stdint.h>

typedef enum {
    LZ77_OK = 0,
    LZ77_ERROR = -1,
    LZ77_NOSPACE = -2,
} lz77_status_e;

typedef struct {
    size_t window_size; // 4096 by default
    size_t min_match_length; // 4 by default
    /* One little-endian match word of 2 or 4 bytes.
     * Length is the low match_length_bits; distance is the next
     * match_distance_bits. The two widths sum to 16 or 32. */
    size_t match_length_bits;
    size_t match_distance_bits;
} lz77_config_t;

typedef struct {
    size_t length;
    size_t distance;
} match_result_t;

/* dst_size is the capacity of dst on entry and the number of bytes written on success. */
lz77_status_e   lz77_compress(const uint8_t *src,
                              size_t src_size,
                              uint8_t *dst,
                              size_t *dst_size,
                              lz77_config_t *config);

lz77_status_e   lz77_decompress(const uint8_t *src,
                              size_t src_size,
                              uint8_t *dst,
                              size_t *dst_size,
                              lz77_config_t *config);

#endif