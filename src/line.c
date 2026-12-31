#include "line.h"
#include <stdio.h>
#include <string.h>

// Accessibility uses UTF-16 offsets. Vim uses UTF-8 byte offsets.
static inline uint32_t utf16_units(unsigned char byte) {
  if ((byte & 0xC0) == 0x80) return 0;
  return byte >= 0xF0 ? 2 : 1;
}

static inline uint32_t utf16_length(const char* text, uint32_t bytes) {
  uint32_t length = 0;
  for (uint32_t i = 0; i < bytes; i++) length += utf16_units(text[i]);
  return length;
}

struct line* line_create() {
  return calloc(1, sizeof(struct line));
}

bool line_set_text(struct line* line, char* text) {
  if (!text) return false;

  size_t len = strlen(text);
  char* raw = realloc(line->raw, len + 1);
  if (!raw) return false;
  line->raw = raw;
  line->length = utf16_length(text, len);
  memcpy(line->raw, text, len + 1);
  line->raw_length = len;
  return true;
}

void line_clear(struct line* line) {
  if (line->raw) free(line->raw);
  line->raw = NULL;
  line->cursor_offset = 0;
  line->length = 0;
  line->raw_length = 0;
}

void line_destroy(struct line* line) {
  line_clear(line);
  free(line);
}

uint32_t line_get_position_from_raw_position(struct line* line,
                                             uint32_t raw_pos) {
  if (line->raw_length >= raw_pos)
    return utf16_length(line->raw, raw_pos);
  return 0;
}

uint32_t line_get_raw_position_from_position(struct line* line, uint32_t pos) {
  for (uint32_t i = 0; i < line->raw_length; i++) {
    uint32_t units = utf16_units(line->raw[i]);
    if (pos < units) return i;
    pos -= units;
  }
  return line->raw_length;
}

