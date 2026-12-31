#include "helpers.h"
#include <limits.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
bool vfork_exec(char *command, struct env_vars* env_vars) {
    int pid = vfork();
    if (pid == -1) return false;
    if (pid !=  0) return true;

    alarm(FORK_TIMEOUT);

    if (env_vars) {
      for (int i = 0; i < env_vars->count; i++) {
        setenv(env_vars->vars[i]->key, env_vars->vars[i]->value, 1);
      }
    }

    char *exec[] = { "/usr/bin/env", "sh", "-c", command, NULL};
    exit(execvp(exec[0], exec));
}
#pragma clang diagnostic pop

char* cfstring_get_cstring(CFStringRef text_ref) {
  if (CFGetTypeID(text_ref) != CFStringGetTypeID()) return NULL;
  CFIndex length = CFStringGetLength(text_ref);
  CFIndex size = CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8);
  if (size < 0 || size >= INT_MAX) return NULL;
  char* buf = malloc(size + 1);
  if (!buf) return NULL;

  CFIndex used = 0;
  CFIndex converted = CFStringGetBytes(text_ref, CFRangeMake(0, length),
                                       kCFStringEncodingUTF8, 0, false,
                                       (UInt8*)buf, size, &used);
  // Skip fields that libvim's C strings cannot represent in full.
  if (converted != length || memchr(buf, '\0', used)) {
    free(buf);
    return NULL;
  }
  buf[used] = '\0';
  return buf;
}

char* string_copy(char* s) {
  int length = strlen(s);
  char* result = malloc(length + 1);
  if (!result) return NULL;

  memcpy(result, s, length);
  result[length] = '\0';
  return result;
}

const char* get_name_for_pid(uint64_t pid) {
  return [[[NSRunningApplication runningApplicationWithProcessIdentifier:pid] localizedName] UTF8String];
}

const char* read_file(char* path) {
  struct stat buffer;

  if (stat(path, &buffer) != 0 || buffer.st_mode & S_IFDIR)
    return NULL;

  int fd = open(path, O_RDONLY);
  int len = lseek(fd, 0, SEEK_END);
  char* file = mmap(0, len, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);

  return string_copy(file);
}

