#include "png_out.h"

#include <png.h>
#include <stdio.h>

#include <vector>

bool writePng(const char* path, const uint16_t* fb, int w, int h) {
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  png_infop info = png ? png_create_info_struct(png) : nullptr;
  if (!png || !info || setjmp(png_jmpbuf(png))) {
    if (png) png_destroy_write_struct(&png, info ? &info : nullptr);
    fclose(f);
    return false;
  }
  png_init_io(png, f);
  png_set_IHDR(png, info, (png_uint_32)w, (png_uint_32)h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
               PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_write_info(png, info);
  std::vector<uint8_t> row((size_t)w * 3);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const uint16_t p = fb[(size_t)y * w + x];
      const unsigned r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
      row[(size_t)x * 3 + 0] = (uint8_t)((r << 3) | (r >> 2));
      row[(size_t)x * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
      row[(size_t)x * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
    }
    png_write_row(png, row.data());
  }
  png_write_end(png, nullptr);
  png_destroy_write_struct(&png, &info);
  fclose(f);
  return true;
}
