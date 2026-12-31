#include "buffer.h"
#include <assert.h>
#include <stdio.h>

// Keep the test independent of the user's configuration and mode script.
const char* read_file(char* path) { return NULL; }
bool vfork_exec(char* command, struct env_vars* env_vars) { return true; }
char* string_copy(char* text) { return strdup(text); }

static void import_text(struct buffer* buffer, const char* text) {
  char* value = strdup(text);
  assert(value);
  bool success = buffer_revsync_text(buffer, value);
  free(value);
  assert(success);
  assert(strcmp(buffer->raw, text) == 0);
  assert(!buffer->did_change);
}

int main(void) {
  struct buffer buffer = {0};
  buffer_begin(&buffer);
  vimExecute("set expandtab");

  buffer_clear(&buffer);
  import_text(&buffer, "abc");
  buffer.cursor.position = 3;
  buffer_revsync_cursor(&buffer);
  buffer_input(&buffer, 'd', 1);
  assert(strcmp(buffer.raw, "abcd") == 0);
  buffer_input(&buffer, 0x1B, 1);
  buffer_input(&buffer, 'u', 1);
  assert(strcmp(buffer.raw, "abc") == 0);

  buffer_clear(&buffer);
  import_text(&buffer, "one\ttwo\n\ncafé 🐈\n");
  assert(vimGetMode() & INSERT);
  assert(buffer.line_count == 4);
  assert(strcmp(vimBufferGetLine(buffer.vbuf, 1), "one\ttwo") == 0);
  assert(strcmp(vimBufferGetLine(buffer.vbuf, 4), "") == 0);
  buffer.cursor.position = 16;
  buffer_revsync_cursor(&buffer);
  assert(vimCursorGetLine() == 3);
  assert(vimCursorGetColumn() == strlen("café 🐈"));
  assert(buffer.cursor.position == 16);

  buffer_input(&buffer, 0x1B, 1);
  import_text(&buffer, "\tnew\r\nvalue");
  assert(vimGetMode() & NORMAL);
  assert(buffer.vbuf->b_u_numhead == 0);

  import_text(&buffer, "abc");
  buffer_input(&buffer, '0', 1);
  buffer_input(&buffer, 'x', 1);
  assert(buffer.did_change);
  assert(strcmp(buffer.raw, "bc") == 0);
  import_text(&buffer, "bc");
  buffer_input(&buffer, 'u', 1);
  assert(strcmp(buffer.raw, "abc") == 0);

  buffer_input(&buffer, 'x', 1);
  import_text(&buffer, "first\nsecond\nthird");
  assert(buffer.vbuf->b_u_numhead == 0);
  buffer_input(&buffer, 'G', 1);
  buffer_input(&buffer, 'v', 1);
  buffer_input(&buffer, 'k', 1);
  import_text(&buffer, "");
  assert(buffer.line_count == 1);
  assert(buffer.cursor.position == 0);
  assert(buffer.cursor.selection == 0);
  assert(vimGetMode() & VISUAL);

  buffer_clear(&buffer);
  import_text(&buffer, "ab");
  assert(vimGetMode() & INSERT);
  assert(buffer.vbuf->b_u_numhead == 0);
  buffer_input(&buffer, 0x1B, 1);
  buffer_input(&buffer, 'l', 1);
  buffer_input(&buffer, 'v', 1);
  assert(vimCursorGetColumn() == 1);
  import_text(&buffer, "éa");
  pos_T start, end;
  vimVisualGetRange(&start, &end);
  assert(start.col == 0 && end.col == 0);

  import_text(&buffer, "🐈");
  assert(buffer.cursor.selection == 2);
  buffer_input(&buffer, 0x1B, 1);
  assert(vimGetMode() & NORMAL);
  assert(buffer.cursor.selection == 2);
  import_text(&buffer, "e\u0301x");
  buffer.cursor.position = 2;
  buffer.cursor.selection = 0;
  buffer_revsync_cursor(&buffer);
  assert(buffer.cursor.position == 0);
  assert(buffer.cursor.selection == 2);
  import_text(&buffer, "");
  assert(buffer.cursor.selection == 0);
  buffer_clear(&buffer);
  puts("Field import tests passed.");
  return 0;
}
