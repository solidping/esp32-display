#include "png.h"

#include <string.h>

#define WIDTH_MAX 320
#define LINE_MAX (1 + 3 * WIDTH_MAX)

typedef struct {
    png_write_t write;
    void *user;
    uint32_t crc;
} chunk_t;

static uint32_t crc32(uint32_t crc, const uint8_t *data, size_t size)
{
    // Four bits at a time: 16 entries instead of 256.
    static const uint32_t table[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c,
    };
    while (size-- > 0) {
        crc ^= *data++;
        crc = crc >> 4 ^ table[crc & 15];
        crc = crc >> 4 ^ table[crc & 15];
    }
    return crc;
}

static void put(chunk_t *chunk, const void *data, size_t size)
{
    chunk->crc = crc32(chunk->crc, data, size);
    chunk->write(chunk->user, data, size);
}

static void put_u32(chunk_t *chunk, uint32_t value)
{
    uint8_t bytes[] = {value >> 24, value >> 16, value >> 8, value};
    put(chunk, bytes, sizeof(bytes));
}

static void begin(chunk_t *chunk, uint32_t size, const char *type)
{
    put_u32(chunk, size);
    chunk->crc = 0xffffffff;
    put(chunk, type, 4);
}

static void end(chunk_t *chunk)
{
    put_u32(chunk, ~chunk->crc);
}

void png_encode(const uint16_t *pixels, int width, int height, png_write_t write, void *user)
{
    chunk_t chunk = {.write = write, .user = user};
    uint32_t line = 1 + 3 * width;
    write(user, "\x89PNG\r\n\x1a\n", 8);

    begin(&chunk, 13, "IHDR");
    put_u32(&chunk, width);
    put_u32(&chunk, height);
    put(&chunk, "\x08\x02\x00\x00\x00", 5); // 8 bits, RGB
    end(&chunk);

    begin(&chunk, 2 + height * (5 + line) + 4, "IDAT");
    put(&chunk, "\x78\x01", 2);
    uint32_t a = 1; // Adler-32
    uint32_t b = 0;
    for (int y = 0; y < height; y++) {
        uint8_t block[] = {y == height - 1, line & 0xff, line >> 8, ~line & 0xff, ~line >> 8 & 0xff};
        uint8_t bytes[LINE_MAX] = {0};
        for (int x = 0; x < width; x++) {
            uint16_t pixel = pixels[y * width + x];
            int r = pixel >> 11;
            int g = pixel >> 5 & 0x3f;
            int blue = pixel & 0x1f;
            bytes[1 + 3 * x] = r << 3 | r >> 2;
            bytes[2 + 3 * x] = g << 2 | g >> 4;
            bytes[3 + 3 * x] = blue << 3 | blue >> 2;
        }
        for (uint32_t i = 0; i < line; i++) {
            a = (a + bytes[i]) % 65521;
            b = (b + a) % 65521;
        }
        put(&chunk, block, sizeof(block));
        put(&chunk, bytes, line);
    }
    put_u32(&chunk, b << 16 | a);
    end(&chunk);

    begin(&chunk, 0, "IEND");
    end(&chunk);
}
