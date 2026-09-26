#include "lz77_internal.h"

#include <stdio.h>
#include <string.h>

static int g_failed;

static void expect(int cond, const char *name)
{
    if (cond)
        return;
    fprintf(stderr, "FAIL %s\n", name);
    g_failed++;
}

static void expect_sz(size_t got, size_t want, const char *name)
{
    if (got == want)
        return;
    fprintf(stderr, "FAIL %s: got %zu, expected %zu\n", name, got, want);
    g_failed++;
}

static void expect_match(match_result_t got, size_t length, size_t distance, const char *name)
{
    if (got.length == length && got.distance == distance)
        return;
    fprintf(stderr, "FAIL %s: length %zu distance %zu, expected %zu %zu\n",
            name, got.length, got.distance, length, distance);
    g_failed++;
}

static void test_find_longest_match(void)
{
    uint8_t buf[16];
    match_result_t match;

    match = find_longest_match(NULL, 4, buf, 4);
    expect_match(match, 0, 0, "null lookahead");

    match = find_longest_match(buf, 4, NULL, 4);
    expect_match(match, 0, 0, "null window");

    memcpy(buf, "abab", 4);
    match = find_longest_match(buf + 2, 2, buf, 1);
    expect_match(match, 0, 0, "window does not end at lookahead");

    memcpy(buf, "abcd", 4);
    match = find_longest_match(buf, 4, buf, 0);
    expect_match(match, 0, 0, "empty window");

    memcpy(buf, "abcxyz", 6);
    match = find_longest_match(buf + 3, 3, buf, 3);
    expect_match(match, 0, 0, "no common prefix");

    memcpy(buf, "xyzz", 4);
    match = find_longest_match(buf + 3, 1, buf, 3);
    expect_match(match, 1, 1, "match on the newest window byte");

    memcpy(buf, "abcdabX", 7);
    match = find_longest_match(buf + 4, 3, buf, 4);
    expect_match(match, 2, 4, "partial match");

    memcpy(buf, "abcabc", 6);
    match = find_longest_match(buf + 3, 2, buf, 3);
    expect_match(match, 2, 3, "lookahead size caps the match");

    memcpy(buf, "abcababc", 8);
    match = find_longest_match(buf + 5, 3, buf, 5);
    expect_match(match, 3, 5, "longer match beats a nearer shorter one");

    memcpy(buf, "abcXabcabc", 10);
    match = find_longest_match(buf + 7, 3, buf, 7);
    expect_match(match, 3, 7, "equal lengths keep the earlier match");

    memcpy(buf, "aaaa", 4);
    match = find_longest_match(buf + 1, 3, buf, 1);
    expect_match(match, 3, 1, "repeated byte overlaps itself");

    memcpy(buf, "abcabcabc", 9);
    match = find_longest_match(buf + 3, 6, buf, 3);
    expect_match(match, 6, 3, "pattern repeat crosses into the lookahead");
}

static void test_bit_field_max(void)
{
    expect_sz(bit_field_max(0), 0, "0 bits");
    expect_sz(bit_field_max(1), 1, "1 bit");
    expect_sz(bit_field_max(5), 31, "5 bits");
    expect_sz(bit_field_max(8), 255, "8 bits");
    expect_sz(bit_field_max(11), 2047, "11 bits");
    expect_sz(bit_field_max(16), 65535, "16 bits");
    expect_sz(bit_field_max(31), 0x7FFFFFFF, "31 bits");
    expect_sz(bit_field_max(sizeof(size_t) * 8), SIZE_MAX, "width of size_t");
    expect_sz(bit_field_max(sizeof(size_t) * 8 + 3), SIZE_MAX, "wider than size_t");
}

static void test_match_word_bytes(void)
{
    lz77_config_t config;
    size_t nbytes;

    nbytes = 42;
    expect(match_word_bytes(NULL, &nbytes) == LZ77_ERROR, "null config");
    expect_sz(nbytes, 42, "null config leaves nbytes unchanged");

    memset(&config, 0, sizeof(config));
    config.match_distance_bits = 11;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "zero length bits");

    config.match_length_bits = 5;
    config.match_distance_bits = 0;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "zero distance bits");

    config.match_length_bits = 32;
    config.match_distance_bits = 11;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "length bits above 31");

    config.match_length_bits = 5;
    config.match_distance_bits = 32;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "distance bits above 31");

    config.match_length_bits = 4;
    config.match_distance_bits = 4;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "sum of 8");

    config.match_length_bits = 8;
    config.match_distance_bits = 16;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "sum of 24");

    config.match_length_bits = 31;
    config.match_distance_bits = 31;
    expect(match_word_bytes(&config, &nbytes) == LZ77_ERROR, "sum of 62");

    config.match_length_bits = 5;
    config.match_distance_bits = 11;
    expect(match_word_bytes(&config, &nbytes) == LZ77_OK, "5 + 11");
    expect_sz(nbytes, 2, "5 + 11 is 2 bytes");

    config.match_length_bits = 1;
    config.match_distance_bits = 15;
    expect(match_word_bytes(&config, &nbytes) == LZ77_OK, "1 + 15");
    expect_sz(nbytes, 2, "1 + 15 is 2 bytes");

    config.match_length_bits = 8;
    config.match_distance_bits = 24;
    expect(match_word_bytes(&config, &nbytes) == LZ77_OK, "8 + 24");
    expect_sz(nbytes, 4, "8 + 24 is 4 bytes");

    config.match_length_bits = 31;
    config.match_distance_bits = 1;
    expect(match_word_bytes(&config, &nbytes) == LZ77_OK, "31 + 1");
    expect_sz(nbytes, 4, "31 + 1 is 4 bytes");
}

static void expect_bytes(const uint8_t *got, const uint8_t *want, size_t n, const char *name)
{
    if (memcmp(got, want, n) == 0)
        return;
    fprintf(stderr, "FAIL %s:", name);
    for (size_t i = 0; i < n; i++)
        fprintf(stderr, " %02x", got[i]);
    fprintf(stderr, "\n");
    g_failed++;
}

static void test_encode_match(void)
{
    lz77_config_t config;
    match_result_t match;
    uint8_t group[8];
    uint8_t want[8];
    size_t n;

    memset(&config, 0, sizeof(config));
    config.match_length_bits = 5;
    config.match_distance_bits = 11;
    match.length = 6;
    match.distance = 3;

    memset(group, 0, sizeof(group));
    n = encode_match(group, match, 0, 1, &config);
    expect_sz(n, 2, "16-bit match width");
    memset(want, 0, sizeof(want));
    want[0] = 0x01;
    want[1] = 0x66;
    want[2] = 0x00;
    expect_bytes(group, want, sizeof(group), "length 6 distance 3 in 5+11");

    memset(group, 0, sizeof(group));
    group[0] = 0x01;
    match.length = 31;
    match.distance = 2047;
    n = encode_match(group, match, 1, 1, &config);
    expect_sz(n, 2, "max 5+11 width");
    memset(want, 0, sizeof(want));
    want[0] = 0x03;
    want[1] = 0xFF;
    want[2] = 0xFF;
    expect_bytes(group, want, sizeof(group), "length 31 distance 2047 ors the flag");

    config.match_length_bits = 8;
    config.match_distance_bits = 24;
    match.length = 0xAB;
    match.distance = 0x010203;
    memset(group, 0x5A, sizeof(group));
    group[0] = 0;
    n = encode_match(group, match, 7, 1, &config);
    expect_sz(n, 4, "32-bit match width");
    memset(want, 0x5A, sizeof(want));
    want[0] = 0x80;
    want[1] = 0xAB;
    want[2] = 0x03;
    want[3] = 0x02;
    want[4] = 0x01;
    expect_bytes(group, want, sizeof(group), "length then distance, little-endian");
}

static lz77_config_t make_config(size_t window, size_t min_match,
                                 size_t length_bits, size_t distance_bits)
{
    lz77_config_t config;

    memset(&config, 0, sizeof(config));
    config.window_size = window;
    config.min_match_length = min_match;
    config.match_length_bits = length_bits;
    config.match_distance_bits = distance_bits;
    return (config);
}

static void expect_roundtrip(const uint8_t *src, size_t src_len,
                             const uint8_t *compressed, size_t compressed_len,
                             lz77_config_t *config, const char *name)
{
    uint8_t comp[128];
    uint8_t out[128];
    size_t cap;
    size_t out_cap;

    memset(comp, 0xA5, sizeof(comp));
    memset(out, 0xA5, sizeof(out));
    cap = sizeof(comp);
    expect(lz77_compress(src, src_len, comp, &cap, config) == LZ77_OK, name);
    expect_sz(cap, compressed_len, name);
    expect(memcmp(comp, compressed, compressed_len) == 0, name);
    expect(comp[compressed_len] == 0xA5, name);
    out_cap = sizeof(out);
    expect(lz77_decompress(comp, compressed_len, out, &out_cap, config) == LZ77_OK, name);
    expect_sz(out_cap, src_len, name);
    expect(memcmp(out, src, src_len) == 0, name);
    expect(out[src_len] == 0xA5, name);
}

static void test_decompress(void)
{
    lz77_config_t config;
    uint8_t out[32];
    size_t cap;
    const uint8_t abcabc[] = "abcabc";
    const uint8_t abcabc_comp[] = {0x08, 'a', 'b', 'c', 0x63, 0x00};
    const uint8_t aaaa[] = "aaaa";
    const uint8_t aaaa_comp[] = {0x02, 'a', 0x23, 0x00};
    const uint8_t digits[] = "012345678";
    const uint8_t digits_comp[] = {
        0x00, '0', '1', '2', '3', '4', '5', '6', '7',
        0x00, '8'
    };
    const uint8_t run[20] = {
        'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a',
        'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a'
    };
    const uint8_t run_comp[] = {0x02, 'a', 0x13, 0x01, 0x00, 0x00};
    const uint8_t truncated[] = {0x01, 0x04};
    const uint8_t zero_distance[] = {0x01, 0x04, 0x00};
    const uint8_t past_window[] = {0x08, 'a', 'a', 'a', 0x64, 0x00};
    const uint8_t short_match[] = {0x01, 0x02, 0x00};

    config = make_config(4096, 3, 5, 11);
    cap = 99;
    expect(lz77_decompress(NULL, 0, NULL, &cap, &config) == LZ77_OK, "empty input");
    expect_sz(cap, 0, "empty input writes nothing");
    cap = sizeof(out);
    expect(lz77_decompress(aaaa_comp, sizeof(aaaa_comp), out, &cap, NULL) == LZ77_ERROR,
           "null config");

    expect_roundtrip(abcabc, 6, abcabc_comp, sizeof(abcabc_comp), &config, "abcabc");
    expect_roundtrip(aaaa, 4, aaaa_comp, sizeof(aaaa_comp), &config, "overlapping aaaa");
    expect_roundtrip(digits, 9, digits_comp, sizeof(digits_comp), &config, "nine literals");

    config = make_config(4096, 4, 8, 24);
    expect_roundtrip(run, 20, run_comp, sizeof(run_comp), &config, "20-byte run in a 32-bit word");

    config = make_config(4096, 3, 5, 11);
    cap = sizeof(out);
    expect(lz77_decompress(truncated, sizeof(truncated), out, &cap, &config) == LZ77_ERROR,
           "truncated match");
    cap = sizeof(out);
    expect(lz77_decompress(zero_distance, sizeof(zero_distance), out, &cap, &config) == LZ77_ERROR,
           "distance 0");
    cap = 3;
    expect(lz77_decompress(aaaa_comp, sizeof(aaaa_comp), out, &cap, &config) == LZ77_NOSPACE,
           "output buffer too small");
    cap = sizeof(out);
    expect(lz77_decompress(short_match, sizeof(short_match), out, &cap, &config) == LZ77_ERROR,
           "match shorter than the minimum");

    config = make_config(2, 4, 5, 11);
    cap = sizeof(out);
    expect(lz77_decompress(past_window, sizeof(past_window), out, &cap, &config) == LZ77_ERROR,
           "distance beyond the window");
}

int main(void)
{
    test_find_longest_match();
    test_bit_field_max();
    test_match_word_bytes();
    test_encode_match();
    test_decompress();
    if (g_failed != 0) {
        fprintf(stderr, "%d test(s) failed\n", g_failed);
        return (1);
    }
    printf("ok\n");
    return (0);
}
