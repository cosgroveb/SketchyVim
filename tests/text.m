#include "helpers.h"
#include <assert.h>

static void check_text(CFStringRef value, const char* expected) {
  char* text = cfstring_get_cstring(value);
  assert(text && strcmp(text, expected) == 0);
  free(text);
}

int main(void) {
  check_text(CFSTR(""), "");
  check_text(CFSTR("café 🐈\n"), "café 🐈\n");

  UniChar characters[] = {'a', 0, 'b'};
  CFStringRef embedded_zero = CFStringCreateWithCharacters(NULL, characters, 3);
  assert(!cfstring_get_cstring(embedded_zero));
  CFRelease(embedded_zero);

  UniChar surrogate = 0xd800;
  CFStringRef incomplete = CFStringCreateWithCharacters(NULL, &surrogate, 1);
  assert(!cfstring_get_cstring(incomplete));
  CFRelease(incomplete);

  assert(!cfstring_get_cstring((CFStringRef)kCFBooleanTrue));
  puts("Field conversion tests passed.");
  return 0;
}
