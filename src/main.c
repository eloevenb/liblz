#include "lz77.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
    fprintf(stderr, "usage: lz77 [-x] [file]\n");
}

static int read_all(FILE *fp, uint8_t **data, size_t *len)
{
    size_t cap;
    size_t n;
    uint8_t *buf;

    cap = 4096;
    n = 0;
    buf = malloc(cap);
    if (buf == NULL)
        return (-1);
    for (;;) {
        size_t got;

        if (n == cap) {
            size_t next;
            uint8_t *grown;

            if (cap > SIZE_MAX / 2) {
                free(buf);
                return (-1);
            }
            next = cap * 2;
            grown = realloc(buf, next);
            if (grown == NULL) {
                free(buf);
                return (-1);
            }
            buf = grown;
            cap = next;
        }
        got = fread(buf + n, 1, cap - n, fp);
        n += got;
        if (got == 0) {
            if (ferror(fp)) {
                free(buf);
                return (-1);
            }
            break;
        }
    }
    *data = buf;
    *len = n;
    return (0);
}

static int write_all(const uint8_t *data, size_t len)
{
    if (len == 0)
        return (0);
    if (fwrite(data, 1, len, stdout) != len)
        return (-1);
    return (0);
}

static lz77_config_t default_config(void)
{
    lz77_config_t config;

    memset(&config, 0, sizeof(config));
    config.window_size = 4096;
    config.min_match_length = 4;
    config.match_length_bits = 16;
    config.match_distance_bits = 16;
    return (config);
}

static int compress_input(const uint8_t *src, size_t src_len, lz77_config_t *config)
{
    size_t dst_len;
    uint8_t *dst;
    lz77_status_e status;

    if (src_len > SIZE_MAX - (src_len + 7) / 8)
        return (-1);
    dst_len = src_len + (src_len + 7) / 8;
    if (dst_len == 0)
        return (0);
    dst = malloc(dst_len);
    if (dst == NULL)
        return (-1);
    status = lz77_compress(src, src_len, dst, &dst_len, config);
    if (status != LZ77_OK) {
        free(dst);
        return (-1);
    }
    if (write_all(dst, dst_len) != 0) {
        free(dst);
        return (-1);
    }
    free(dst);
    return (0);
}

static int decompress_input(const uint8_t *src, size_t src_len, lz77_config_t *config)
{
    size_t dst_cap;
    uint8_t *dst;

    if (src_len == 0)
        return (0);
    dst_cap = src_len < SIZE_MAX / 4 ? src_len * 4 : src_len;
    if (dst_cap < 64)
        dst_cap = 64;
    for (;;) {
        size_t dst_len;
        lz77_status_e status;

        dst = malloc(dst_cap);
        if (dst == NULL)
            return (-1);
        dst_len = dst_cap;
        status = lz77_decompress(src, src_len, dst, &dst_len, config);
        if (status == LZ77_OK) {
            if (write_all(dst, dst_len) != 0) {
                free(dst);
                return (-1);
            }
            free(dst);
            return (0);
        }
        free(dst);
        if (status != LZ77_NOSPACE || dst_cap > SIZE_MAX / 2)
            return (-1);
        dst_cap *= 2;
    }
}

int main(int argc, char **argv)
{
    int decompress;
    const char *path;
    FILE *fp;
    uint8_t *src;
    size_t src_len;
    lz77_config_t config;
    int status;

    decompress = 0;
    path = NULL;
    if (argc == 2 && strcmp(argv[1], "-x") == 0)
        decompress = 1;
    else if (argc == 2)
        path = argv[1];
    else if (argc == 3 && strcmp(argv[1], "-x") == 0) {
        decompress = 1;
        path = argv[2];
    } else if (argc != 1) {
        usage();
        return (1);
    }

    fp = stdin;
    if (path != NULL) {
        fp = fopen(path, "rb");
        if (fp == NULL) {
            perror(path);
            return (1);
        }
    }
    if (read_all(fp, &src, &src_len) != 0) {
        fprintf(stderr, "lz77: failed to read input\n");
        if (path != NULL)
            fclose(fp);
        return (1);
    }
    if (path != NULL)
        fclose(fp);

    config = default_config();
    if (decompress)
        status = decompress_input(src, src_len, &config);
    else
        status = compress_input(src, src_len, &config);
    free(src);
    if (status != 0) {
        fprintf(stderr, "lz77: %s failed\n", decompress ? "decompression" : "compression");
        return (1);
    }
    return (0);
}
