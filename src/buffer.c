#include "buffer.h"
#include "env_vars.h"
#include "line.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void buffer_loadrc(struct buffer* buffer) {
  char* home = getenv("HOME");
  char buf[512];
  snprintf(buf, sizeof(buf), "%s/%s", home, ".config/svim/svimrc");

  char_u* file = (char_u*) read_file(buf);
  if (file) {
    vimExecute(file);
    free(file);
  } 
  vimExecute("set nocindent nosmartindent noautoindent");
}

void buffer_begin(struct buffer* buffer) {
  vimInit(0, NULL);
  buffer->vbuf = vimBufferNew(0);
  vimBufferSetCurrent(buffer->vbuf);
  buffer_loadrc(buffer);
}

static inline bool buffer_update_raw_text(struct buffer* buffer, size_t size) {
  char_u* raw = malloc(size);
  if (!raw) return false;

  char_u* next = raw;
  for (uint32_t i = 0; i < buffer->line_count; i++) {
    struct line* line = buffer->lines[i];
    if (i) *next++ = '\n';
    memcpy(next, line->raw, line->raw_length);
    next += line->raw_length;
  }
  *next = '\0';

  buffer->did_change = !buffer->raw || strcmp(buffer->raw, raw) != 0;
  free(buffer->raw);
  buffer->raw = raw;
  return true;
}

static bool buffer_sync_text(struct buffer* buffer, char_u** expected,
                             size_t count) {
  uint32_t lines = vimBufferGetLineCount(buffer->vbuf);
  // vimBufferSetLines has no return status. Check the whole replacement.
  if (expected && count != lines) goto failed;
  while (buffer->line_count > lines)
    line_destroy(buffer->lines[--buffer->line_count]);

  struct line** resized = realloc(buffer->lines, sizeof(*resized) * lines);
  if (!resized) goto failed;
  buffer->lines = resized;
  while (buffer->line_count < lines) {
    struct line* line = line_create();
    if (!line) goto failed;
    buffer->lines[buffer->line_count++] = line;
  }

  uint32_t offset = 0;
  size_t size = 0;
  for (uint32_t i = 0; i < lines; i++) {
    struct line* line = buffer->lines[i];
    if (!line_set_text(line, vimBufferGetLine(buffer->vbuf, i + 1))) goto failed;
    if (expected && strcmp(line->raw, expected[i]) != 0) goto failed;
    line->cursor_offset = offset;
    offset += line->length + 1;
    size += line->raw_length + 1;
  }
  if (buffer_update_raw_text(buffer, size)) return true;

failed:
  buffer_clear(buffer);
  return false;
}

static long buffer_offset(struct buffer* buffer, pos_T pos, bool after) {
  struct line* line = buffer->lines[pos.lnum - 1];
  if (after) {
    if (pos.col >= line->raw_length) {
      // Only an interior line has a newline to select.
      return line->cursor_offset + line->length + (pos.lnum < buffer->line_count);
    }
    pos.col += utfc_ptr2len((char_u*)line->raw + pos.col);
  }
  return line->cursor_offset + line_get_position_from_raw_position(line, pos.col);
}

static inline void buffer_sync_cursor(struct buffer* buffer) {
  pos_T start = vimCursorGetPosition();
  pos_T end = start;
  if (buffer->cursor.mode & VISUAL) {
    vimVisualGetRange(&start, &end);
    if (LT_POS(end, start)) vimVisualGetRange(&end, &start);

    if (vimVisualGetType() == VISUAL_LINE) {
      struct line* last = buffer->lines[end.lnum - 1];
      buffer->cursor.position = buffer->lines[start.lnum - 1]->cursor_offset;
      buffer->cursor.selection = last->cursor_offset + last->length
                                 - buffer->cursor.position;
      return;
    }
  }

  buffer->cursor.position = buffer_offset(buffer, start, false);
  buffer->cursor.selection = 0;
  if (buffer->cursor.mode & (NORMAL | VISUAL))
    buffer->cursor.selection = buffer_offset(buffer, end, true)
                               - buffer->cursor.position;
}

static inline bool buffer_sync_mode(struct buffer* buffer) {
  uint32_t mode = vimGetMode();
  if (mode & buffer->cursor.mode) return false;
  buffer->cursor.mode = mode;

  return true;
}

static inline bool buffer_sync_cmdline(struct buffer* buffer) {
  char_u* text = vimCommandLineGetText();
  if (!text) return false;
  if (buffer->command_line.raw && strcmp(buffer->command_line.raw, text) == 0)
    return false;
  return line_set_text(&buffer->command_line, text);
}

void buffer_call_script(struct buffer* buffer, bool supported) {
  struct env_vars env_vars;
  env_vars_init(&env_vars);
  char mode_str[3] = "";

  if (supported) {
    if (buffer->cursor.mode & INSERT) {
      snprintf(mode_str, 2, "I");
    }
    else if (buffer->cursor.mode & NORMAL) {
      snprintf(mode_str, 2, "N");
    }
    else if (buffer->cursor.mode & VISUAL) {
      snprintf(mode_str, 2, "V");
    }
    else if (buffer->cursor.mode & CMDLINE) {
      snprintf(mode_str, 2, "C");
    }
    else
      snprintf(mode_str, 2, "_");

    env_vars_set(&env_vars, string_copy("CMDLINE"),
                            string_copy((buffer->command_line.raw
                                         ? buffer->command_line.raw
                                         : ""                      )));
  }

  env_vars_set(&env_vars, string_copy("MODE"),
                          string_copy(mode_str));

  char* home = getenv("HOME");
  char buf[512];
  snprintf(buf, sizeof(buf), "%s/%s", home, ".config/svim/svim.sh");
  vfork_exec(buf, &env_vars);
  env_vars_destroy(&env_vars);
}

static bool buffer_sync(struct buffer* buffer) {
  bool did_change = buffer_sync_mode(buffer);

  if (!buffer_sync_text(buffer, NULL, 0)) return false;

  did_change |= buffer_sync_cmdline(buffer);
  buffer_sync_cursor(buffer);

  if (did_change) buffer_call_script(buffer, true);
  return true;
}

bool buffer_input(struct buffer* buffer, UniChar key, UniCharCount count) {
  if (key == 0x1B) {
    vimKey(NORMAL_MODE);
  }
  else {
    char_u key_str[sizeof(UniChar) * count + 1];
    snprintf(key_str, sizeof(UniChar) * count + 1, "%lc", key);
    vimInput(key_str);
  }

  return buffer_sync(buffer);
}

static void buffer_set_cursor(pos_T pos) {
  vimCursorSetPosition(pos);
  // A byte column can land inside a character or on a combining mark.
  mb_adjust_cursor();
}

static void buffer_replace_lines(struct buffer* buffer, char_u** lines, int count) {
  // Undo records refer to the previous field contents and line numbers.
  u_blockfree(buffer->vbuf);
  u_clearall(buffer->vbuf);
  vimBufferSetLines(buffer->vbuf, 0, -1, lines, count);

  pos_T cursor = vimCursorGetPosition();
  if (vimVisualIsActive()) {
    pos_T start;
    vimVisualGetRange(&start, &cursor);
    buffer_set_cursor(start);
    vimVisualSetStart(vimCursorGetPosition());
  }
  buffer_set_cursor(cursor);
}

bool buffer_revsync_text(struct buffer* buffer, char* text) {
  buffer->did_change = false;
  if (buffer->raw && strcmp(buffer->raw, text) == 0) return true;

  size_t count = 1;
  for (char* p = text; *p; p++)
    if (*p == '\n') count++;

  if (count + vimBufferGetLineCount(buffer->vbuf) >= INT_MAX) return false;
  char_u** lines = malloc(count * sizeof(*lines));
  if (!lines) return false;

  // Field text is data. Keep empty lines, including a final newline.
  for (size_t i = 0; i < count; i++)
    lines[i] = (char_u*)strsep(&text, "\n");

  buffer_replace_lines(buffer, lines, count);
  bool success = buffer_sync_text(buffer, lines, count);
  free(lines);
  if (!success) return false;
  buffer->did_change = false;
  buffer_sync_cursor(buffer);
  return true;
}

void buffer_revsync_cursor(struct buffer* buffer) {
  if (!buffer->line_count) return;
  uint32_t i = 0;
  while (i + 1 < buffer->line_count
         && buffer->lines[i + 1]->cursor_offset <= buffer->cursor.position)
    i++;

  struct line* line = buffer->lines[i];
  long column = buffer->cursor.position - line->cursor_offset;
  if (column < 0) column = 0;
  if (column > line->length) column = line->length;

  // On leaving insert mode Vim selects the character before the caret.
  if ((buffer->cursor.mode & NORMAL) && !buffer->cursor.selection && column)
    column--;
  pos_T pos = {i + 1, line_get_raw_position_from_position(line, column), 0};
  buffer_set_cursor(pos);
  buffer_sync_cursor(buffer);
}

void buffer_clear(struct buffer* buffer) {
  if (buffer->raw) free(buffer->raw);
  for (int i = 0; i < buffer->line_count; i++)
    line_destroy(buffer->lines[i]);
  if (buffer->lines) free(buffer->lines);
  line_clear(&buffer->command_line);

  buffer->cursor = (struct cursor){0, 0, 0};
  buffer->did_change = false;
  buffer->line_count = 0;
  buffer->lines = NULL;
  buffer->raw = NULL;
  vimKey(NORMAL_MODE);
  vimKey(NORMAL_MODE);
  char_u* empty = (char_u*)"";
  buffer_replace_lines(buffer, &empty, 1);
  vimInput(INSERT_MODE);
}
