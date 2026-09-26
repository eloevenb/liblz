#ifndef LZ77_INTERNAL_H
# define LZ77_INTERNAL_H

# include "lz77.h"

size_t          bit_field_max(size_t bits);

lz77_status_e   match_word_bytes(const lz77_config_t *config, size_t *nbytes);

match_result_t  find_longest_match(const uint8_t *lookahead_buffer,
                                    size_t lookahead_size,
                                    const uint8_t *window_begin,
                                    size_t window_size);

size_t          encode_match(uint8_t *group_begin,
                             match_result_t match,
                             int group_nb_token,
                             int i,
                             lz77_config_t *config);

#endif
