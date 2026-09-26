#include "lz77.h"
#include "lz77_internal.h"

static size_t min(size_t a, size_t b)
{
    return (a < b ? a : b);
}

size_t bit_field_max(size_t bits)
{
    if (bits >= sizeof(size_t) * 8)
        return (SIZE_MAX);
    return (((size_t)1 << bits) - 1);
}

lz77_status_e match_word_bytes(const lz77_config_t *config, size_t *nbytes)
{
    size_t bits;

    if (config == NULL
        || config->match_length_bits == 0 || config->match_length_bits >= 32
        || config->match_distance_bits == 0 || config->match_distance_bits >= 32)
        return (LZ77_ERROR);
    bits = config->match_length_bits + config->match_distance_bits;
    if (bits != 16 && bits != 32)
        return (LZ77_ERROR);
    *nbytes = bits / 8;
    return (LZ77_OK);
}

/**
 * @brief Find the longest match in the sliding window
 * This is a bruteforce algorithm that starts from the smallest matches
 * and increases the match length until the maximum match length is reached
 * @param lookahead_buffer 
 * @param window_begin 
 * @param lookahead_size 
 * @param window_size 
 * @return match_result_t 
 */
match_result_t find_longest_match(const uint8_t *lookahead_buffer,
                                    size_t lookahead_size,
                                    const uint8_t *window_begin,
                                    size_t window_size)
{
    match_result_t longest_match = {0, 0};
    if (!lookahead_buffer || !window_begin || (window_begin + window_size) != lookahead_buffer)
        return (longest_match);

    for (size_t i = 0; i < window_size; i++) {
        size_t match_length = 0;
        size_t match_distance = window_size - i;
        /* The window and lookahead are adjacent in src, so a match may
         * run past the window (length > distance) and repeat a pattern. */
        while (match_length < lookahead_size &&
            lookahead_buffer[match_length] == window_begin[i + match_length]) {
                match_length++;
        }
        if (match_length > longest_match.length) {
            longest_match.length = match_length;
            longest_match.distance = match_distance;
        }
    }
    return (longest_match);
}

size_t encode_match(uint8_t *group_begin, match_result_t match, int group_nb_token, int i, lz77_config_t *config)
{
    uint32_t packed;
    size_t nbytes;
    size_t b;

    *group_begin |= (uint8_t)(1u << group_nb_token);
    packed = (uint32_t)match.length
        | ((uint32_t)match.distance << config->match_length_bits);
    nbytes = (config->match_length_bits + config->match_distance_bits) / 8;
    for (b = 0; b < nbytes; b++)
        group_begin[i + (int)b] = (uint8_t)(packed >> (b * 8));
    return (nbytes);
}

/**
 * @brief Compress the source data using the LZ77 algorithm.
 *
 * @param src The source data to compress.
 * @param src_size The size of the source data.
 * @param dst The destination data to store the compressed data.
 * @param dst_size The size of the destination data.
 * @return The status of the compression.
 */
lz77_status_e   lz77_compress(const uint8_t *src,
                              size_t src_size,
                              uint8_t *dst,
                              size_t *dst_size,
                              lz77_config_t *config)
{
    const uint8_t *lookahead_buffer;
    const uint8_t *window_begin;
    uint8_t *group_begin;
    match_result_t match;
    size_t  lookahead_size;
    size_t  window_size;
    size_t  max_length;
    size_t  max_distance;
    size_t  match_bytes;
    size_t  token_bytes;
    int     group_nb_token;
    int     use_match;
    int     i;

    if (dst_size == NULL || match_word_bytes(config, &match_bytes) != LZ77_OK)
        return (LZ77_ERROR);
    if (src_size == 0) {
        *dst_size = 0;
        return (LZ77_OK);
    }
    if (src == NULL || dst == NULL)
        return (LZ77_ERROR);
    max_length = bit_field_max(config->match_length_bits);
    max_distance = bit_field_max(config->match_distance_bits);
    lookahead_buffer = src;
    window_begin = src;
    group_begin = dst;
    while (lookahead_buffer - src < src_size)
    {
        if ((size_t)(group_begin - dst) >= *dst_size)
            return (LZ77_NOSPACE);
        *group_begin = 0;
        group_nb_token = 0;
        i = 1;
        while (group_nb_token < 8 && lookahead_buffer - src < src_size)
        {
            lookahead_size = min(max_length, src_size - (lookahead_buffer - src));
            window_size = min(config->window_size, (size_t)(lookahead_buffer - window_begin));
            window_size = min(window_size, max_distance);
            window_begin = lookahead_buffer - window_size;

            match = find_longest_match(lookahead_buffer, lookahead_size, window_begin, window_size);
            use_match = match.length > 0 && match.length >= config->min_match_length;
            token_bytes = use_match ? match_bytes : 1;
            if ((size_t)(group_begin - dst) + (size_t)i + token_bytes > *dst_size)
                return (LZ77_NOSPACE);
            if (use_match) {
                i += (int)encode_match(group_begin, match, group_nb_token, i, config);
                lookahead_buffer += match.length;
            } else {
                group_begin[i] = *lookahead_buffer++;
                i += 1;
            }
            group_nb_token++;
        }
        group_begin += i;
    }

    *dst_size = (size_t)(group_begin - dst);
    return (LZ77_OK);
}

/**
 * @brief Decompress the source data using the LZ77 algorithm.
 *
 * @param src The source data to decompress.
 * @param src_size The size of the source data.
 * @param dst The destination data to store the decompressed data.
 * @param dst_size The size of the destination data.
 * @return The status of the decompression.
 */
lz77_status_e   lz77_decompress(const uint8_t *src,
                              size_t src_size,
                              uint8_t *dst,
                              size_t *dst_size,
                              lz77_config_t *config)
{
    const uint8_t *in;
    uint8_t *out;
    size_t match_bytes;
    size_t max_length;
    size_t max_distance;
    int bit;

    if (dst_size == NULL || match_word_bytes(config, &match_bytes) != LZ77_OK)
        return (LZ77_ERROR);
    if (src_size == 0) {
        *dst_size = 0;
        return (LZ77_OK);
    }
    if (src == NULL || dst == NULL)
        return (LZ77_ERROR);
    max_length = bit_field_max(config->match_length_bits);
    max_distance = bit_field_max(config->match_distance_bits);
    in = src;
    out = dst;
    while ((size_t)(in - src) < src_size)
    {
        uint8_t flags;

        flags = *in++;
        for (bit = 0; bit < 8; bit++)
        {
            if (flags & (uint8_t)(1u << bit))
            {
                uint32_t packed;
                size_t b;
                size_t length;
                size_t distance;
                size_t produced;
                size_t n;

                if ((size_t)(in - src) + match_bytes > src_size)
                    return (LZ77_ERROR);
                packed = 0;
                for (b = 0; b < match_bytes; b++)
                    packed |= (uint32_t)in[b] << (b * 8);
                in += match_bytes;
                length = packed & (uint32_t)max_length;
                distance = (packed >> config->match_length_bits) & (uint32_t)max_distance;
                produced = (size_t)(out - dst);
                if (length == 0 || length < config->min_match_length)
                    return (LZ77_ERROR);
                if (distance == 0 || distance > produced || distance > config->window_size)
                    return (LZ77_ERROR);
                if (length > *dst_size - produced)
                    return (LZ77_NOSPACE);
                {
                    uint8_t *from;

                    from = out - distance;
                    for (n = 0; n < length; n++)
                        out[n] = from[n];
                }
                out += length;
            }
            else if ((size_t)(in - src) >= src_size)
            {
                uint8_t rest;

                rest = (uint8_t)~((1u << bit) - 1);
                if ((flags & rest) != 0)
                    return (LZ77_ERROR);
                *dst_size = (size_t)(out - dst);
                return (LZ77_OK);
            }
            else
            {
                if ((size_t)(out - dst) >= *dst_size)
                    return (LZ77_NOSPACE);
                *out++ = *in++;
            }
        }
    }
    *dst_size = (size_t)(out - dst);
    return (LZ77_OK);
}