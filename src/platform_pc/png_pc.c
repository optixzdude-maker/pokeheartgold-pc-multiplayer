/*
 * png_pc.c - PNG files without an image library: a writer (RGBA8,
 * uncompressed) for screenshots and frame dumps, a reader for characters.c.
 */
#include "platform_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_table[256];

static void crc_init(void) {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) {
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        }
        crc_table[n] = c;
    }
}

static uint32_t crc_update(uint32_t crc, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc = crc_table[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc;
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* Writes a chunk; `data` may be split in two parts (header + payload). */
static void chunk(FILE *f, const char *type, const uint8_t *data, size_t len) {
    uint8_t hdr[8];
    put32(hdr, (uint32_t)len);
    memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, f);
    if (len) {
        fwrite(data, 1, len, f);
    }
    uint32_t crc = crc_update(0xFFFFFFFFu, (const uint8_t *)type, 4);
    crc = crc_update(crc, data, len) ^ 0xFFFFFFFFu;
    uint8_t c[4];
    put32(c, crc);
    fwrite(c, 1, 4, f);
}

bool pc_write_png(const char *path, const uint32_t *rgba, int width, int height) {
    static bool crc_ready;
    if (!crc_ready) {
        crc_init();
        crc_ready = true;
    }
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return false;
    }
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    fwrite(sig, 1, 8, f);

    uint8_t ihdr[13];
    put32(ihdr, (uint32_t)width);
    put32(ihdr + 4, (uint32_t)height);
    ihdr[8] = 8;    /* bit depth */
    ihdr[9] = 6;    /* RGBA */
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, sizeof ihdr);

    /* Raw scanlines (filter byte 0 + pixels), wrapped in a zlib stream of
     * stored deflate blocks (max 65535 bytes each). */
    size_t row = (size_t)width * 4 + 1;
    size_t raw_len = row * (size_t)height;
    size_t blocks = (raw_len + 65534) / 65535;
    size_t z_len = 2 + raw_len + blocks * 5 + 4;
    uint8_t *z = malloc(z_len);
    uint8_t *raw = malloc(raw_len);
    if (z == NULL || raw == NULL) {
        free(z);
        free(raw);
        fclose(f);
        return false;
    }
    for (int y = 0; y < height; y++) {
        uint8_t *r = raw + row * (size_t)y;
        r[0] = 0;
        for (int x = 0; x < width; x++) {
            uint32_t p = rgba[(size_t)y * (size_t)width + (size_t)x];   /* R | G<<8 | B<<16 | A<<24 */
            r[1 + x * 4 + 0] = (uint8_t)p;
            r[1 + x * 4 + 1] = (uint8_t)(p >> 8);
            r[1 + x * 4 + 2] = (uint8_t)(p >> 16);
            r[1 + x * 4 + 3] = (uint8_t)(p >> 24);
        }
    }
    size_t o = 0;
    z[o++] = 0x78;
    z[o++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t pos = 0; pos < raw_len;) {
        size_t n = raw_len - pos > 65535 ? 65535 : raw_len - pos;
        z[o++] = pos + n == raw_len ? 1 : 0;
        z[o++] = (uint8_t)n;
        z[o++] = (uint8_t)(n >> 8);
        z[o++] = (uint8_t)~n;
        z[o++] = (uint8_t)(~n >> 8);
        memcpy(z + o, raw + pos, n);
        for (size_t i = 0; i < n; i++) {
            a = (a + raw[pos + i]) % 65521;
            b = (b + a) % 65521;
        }
        o += n;
        pos += n;
    }
    put32(z + o, (b << 16) | a);
    o += 4;
    chunk(f, "IDAT", z, o);
    chunk(f, "IEND", NULL, 0);
    free(z);
    free(raw);
    return fclose(f) == 0;
}

/* ---------------------------------------------------------------- reading */

typedef struct {
    const uint8_t *in;
    size_t in_len, in_pos;
    uint32_t bits;
    int nbits;
    uint8_t *out;
    size_t out_len, out_pos;
    bool bad;
} Inflate;

typedef struct { uint16_t count[16], symbol[288]; } Huffman;

static int take(Inflate *s, int n) {
    while (s->nbits < n) {
        if (s->in_pos == s->in_len) {
            s->bad = true;
            return 0;
        }
        s->bits |= (uint32_t)s->in[s->in_pos++] << s->nbits;
        s->nbits += 8;
    }
    int v = (int)(s->bits & ((1u << n) - 1));
    s->bits >>= n;
    s->nbits -= n;
    return v;
}

static void huffman_make(Huffman *h, const uint8_t *length, int n) {
    uint16_t at[16];
    memset(h, 0, sizeof *h);
    for (int i = 0; i < n; i++) {
        h->count[length[i]]++;
    }
    h->count[0] = 0;
    at[1] = 0;
    for (int i = 1; i < 15; i++) {
        at[i + 1] = (uint16_t)(at[i] + h->count[i]);
    }
    for (int i = 0; i < n; i++) {
        if (length[i] != 0) {
            h->symbol[at[length[i]]++] = (uint16_t)i;
        }
    }
}

static int decode(Inflate *s, const Huffman *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16 && !s->bad; len++) {
        code |= take(s, 1);
        int count = h->count[len];
        if (code - count < first) {
            return h->symbol[index + code - first];
        }
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    s->bad = true;
    return 0;
}

static void put_out(Inflate *s, uint8_t v) {
    if (s->out_pos == s->out_len) {
        s->bad = true;
    } else {
        s->out[s->out_pos++] = v;
    }
}

static void inflate_codes(Inflate *s, const Huffman *lengths, const Huffman *distances) {
    static const uint16_t len_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const uint8_t len_extra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const uint16_t dist_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    while (!s->bad) {
        int v = decode(s, lengths);
        if (v < 256) {
            put_out(s, (uint8_t)v);
            continue;
        }
        if (v == 256) {
            return;
        }
        v -= 257;
        if (v >= 29) {
            break;
        }
        int n = len_base[v] + take(s, len_extra[v]), d = decode(s, distances);
        if (d >= 30) {
            break;
        }
        size_t back = (size_t)dist_base[d] + (size_t)take(s, d < 2 ? 0 : d / 2 - 1);
        if (s->bad || back > s->out_pos) {
            break;
        }
        while (n-- > 0 && !s->bad) {
            put_out(s, s->out[s->out_pos - back]);
        }
    }
    s->bad = true;
}

static bool inflate_all(Inflate *s) {
    static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    uint8_t length[320];
    Huffman lengths, distances;
    int last = 0;
    take(s, 16);   /* zlib header */
    while (!last && !s->bad) {
        last = take(s, 1);
        int type = take(s, 2);
        if (type == 0) {
            s->bits = 0;
            s->nbits = 0;
            int n = take(s, 16);
            take(s, 16);
            while (n-- > 0 && !s->bad) {
                put_out(s, (uint8_t)take(s, 8));
            }
        } else if (type == 1) {
            for (int i = 0; i < 288; i++) {
                length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            }
            huffman_make(&lengths, length, 288);
            memset(length, 5, 30);
            huffman_make(&distances, length, 30);
            inflate_codes(s, &lengths, &distances);
        } else if (type == 2) {
            int nlen = take(s, 5) + 257, ndist = take(s, 5) + 1, ncode = take(s, 4) + 4, i = 0;
            memset(length, 0, sizeof length);
            for (int k = 0; k < ncode; k++) {
                length[order[k]] = (uint8_t)take(s, 3);
            }
            huffman_make(&lengths, length, 19);
            if (nlen > 286) {
                return false;
            }
            while (i < nlen + ndist && !s->bad) {
                int v = decode(s, &lengths);
                if (v < 16) {
                    length[i++] = (uint8_t)v;
                    continue;
                }
                uint8_t value = v == 16 && i > 0 ? length[i - 1] : 0;
                int n = v == 16 ? 3 + take(s, 2) : v == 17 ? 3 + take(s, 3) : 11 + take(s, 7);
                if (i + n > nlen + ndist) {
                    return false;
                }
                while (n-- > 0) {
                    length[i++] = value;
                }
            }
            huffman_make(&lengths, length, nlen);
            huffman_make(&distances, length + nlen, ndist);
            inflate_codes(s, &lengths, &distances);
        } else {
            return false;
        }
    }
    return !s->bad;
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

uint8_t *pc_read_png(const char *path, int *width, int *height, uint32_t colours[256]) {
    static uint8_t file[1 << 18];
    uint8_t *data = NULL, *raw = NULL, *out = NULL;
    size_t size, data_len = 0;
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    size = fread(file, 1, sizeof file, f);
    fclose(f);
    memset(colours, 0, 256 * sizeof colours[0]);
    if (size < 33 || memcmp(file, "\x89PNG\r\n\x1a\n", 8) != 0 || memcmp(file + 12, "IHDR", 4) != 0) {
        return NULL;
    }
    uint32_t w = get32(file + 16), h = get32(file + 20), depth = file[24];
    if (w == 0 || h == 0 || w > 2048 || h > 2048 || file[25] != 3 || file[28] != 0 || (depth != 1 && depth != 2 && depth != 4 && depth != 8)) {
        return NULL;   /* only pictures with a palette */
    }
    data = malloc(size);
    for (size_t pos = 8; data != NULL && pos + 12 <= size;) {
        size_t n = get32(file + pos);
        if (n > size - pos - 12) {
            break;
        }
        if (memcmp(file + pos + 4, "IDAT", 4) == 0) {
            memcpy(data + data_len, file + pos + 8, n);
            data_len += n;
        } else if (memcmp(file + pos + 4, "PLTE", 4) == 0) {
            for (size_t i = 0; i < n / 3 && i < 256; i++) {
                const uint8_t *c = file + pos + 8 + 3 * i;
                colours[i] = (uint32_t)c[0] | (uint32_t)c[1] << 8 | (uint32_t)c[2] << 16 | 0xFF000000u;
            }
        }
        pos += n + 12;
    }
    size_t row = (w * depth + 7) / 8;
    raw = malloc((row + 1) * h);
    out = malloc((size_t)w * h);
    Inflate s = { .in = data, .in_len = data_len, .out = raw, .out_len = (row + 1) * h };
    bool ok = data != NULL && raw != NULL && out != NULL && inflate_all(&s) && s.out_pos == s.out_len;
    for (uint32_t y = 0; y < h && ok; y++) {
        uint8_t *line = raw + y * (row + 1) + 1;
        const uint8_t *above = y > 0 ? line - (row + 1) : NULL;
        for (size_t i = 0; i < row; i++) {   /* at most one byte per pixel: the one before is i - 1 */
            int a = i > 0 ? line[i - 1] : 0, b = above ? above[i] : 0, c = above && i > 0 ? above[i - 1] : 0;
            int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
            switch (line[-1]) {
            case 1: line[i] += (uint8_t)a; break;
            case 2: line[i] += (uint8_t)b; break;
            case 3: line[i] += (uint8_t)((a + b) / 2); break;
            case 4: line[i] += (uint8_t)(pa <= pb && pa <= pc ? a : pb <= pc ? b : c); break;
            default: break;
            }
        }
        for (uint32_t x = 0; x < w; x++) {
            out[(size_t)y * w + x] = (uint8_t)(line[x * depth / 8] >> (8 - depth - x * depth % 8) & ((1u << depth) - 1));
        }
    }
    free(data);
    free(raw);
    if (!ok) {
        free(out);
        return NULL;
    }
    *width = (int)w;
    *height = (int)h;
    return out;
}
