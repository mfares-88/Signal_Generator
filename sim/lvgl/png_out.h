#pragma once
#include <stdint.h>
// RGB565 framebuffer -> RGB PNG. Returns false on any I/O error.
bool writePng(const char* path, const uint16_t* fb, int w, int h);
