#ifndef _FANTOM_FILE_VIEW__HEADER
#define _FANTOM_FILE_VIEW__HEADER

#include <stdint.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>

#define FFV_Ui64Fmt "%"PRIu64

#ifdef _WIN32
#    define VC_EXTRALEAN
#    define WIN32_LEAN_AND_MEAN
#    include <windows.h>
typedef DWORD Ffv_Error;
#else
#    include <sys/mman.h>
#    include <sys/stat.h>
#    include <fcntl.h>
#    include <unistd.h>
typedef int Ffv_Error;
_Static_assert(sizeof(((struct stat*)0)->st_size) >= sizeof(uint64_t), "st_size is too small");
#endif // _WIN32

#ifndef FFV_LOG_ERROR
#    ifdef FFV_LOG_NONE
#        define FFV_LOG_ERROR(...)
#    else
#        include <stdio.h>
#        define FFV_LOG_ERROR(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#    endif// FFV_LOG_NONE
#endif// FFV_LOG_ERROR

#ifndef FFV_DEF
#    define FFV_DEF
#endif// FFV_DEF


typedef struct {
  const char *path;
  void *data;
  uint64_t len;
#ifdef _WIN32
  HANDLE h2fd;
  HANDLE h2map;
#else
  int fd;
#endif
} FFV_File;

FFV_DEF bool ffv_read_file(const char *file_path, FFV_File *out, Ffv_Error *error);
FFV_DEF void ffv_close_read(FFV_File *file);

#endif // _FANTOM_FILE_VIEW__HEADER

#if defined(FANTOM_FVIEW_IMPLEMENTATION) && !defined(_FANTOM_FILE_VIEW_IMPLEMENTATION_H)
#define _FANTOM_FILE_VIEW_IMPLEMENTATION_H

#ifndef _WIN32
#    include <errno.h>
#endif// _WIN32


FFV_DEF bool ffv_read_file(const char *file_path, FFV_File *out, Ffv_Error *error) {
  bool result = true;
  FFV_File file = { .path = file_path };

#ifdef _WIN32
  wchar_t *path_w = NULL;
  int wide_len = MultiByteToWideChar(CP_UTF8, 0, file_path, -1, NULL, 0);
  if (wide_len <= 0) {
    DWORD err = GetLastError();
    if (error) *error = err;
    FFV_LOG_ERROR("Invalid UTF-8 path (Win32 Error: %lu)", err);
    result = false; goto defer;
  }
  path_w = (wchar_t*)_alloca(wide_len*sizeof(wchar_t));
  MultiByteToWideChar(CP_UTF8, 0, file_path, -1, path_w, wide_len);

  file.h2fd = CreateFileW(path_w, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (file.h2fd == INVALID_HANDLE_VALUE) {
    DWORD err = GetLastError();
    if (error) *error = err;
    FFV_LOG_ERROR("Could not open file %s (Win32 Error: %lu)", file_path, err);
    result = false; goto defer;
  }

  LARGE_INTEGER size;
  if (!GetFileSizeEx(file.h2fd, &size)) {
    DWORD err = GetLastError();
    if (error) *error = err;
    FFV_LOG_ERROR("Could not get file size for %s (Win32 Error: %lu)", file_path, err);
    CloseHandle(file.h2fd);
    result = false; goto defer;
  }
  file.len = (uint64_t)size.QuadPart;

  file.h2map = CreateFileMapping(file.h2fd, NULL, PAGE_READONLY, 0, 0, NULL);
  if (!file.h2map) {
    DWORD err = GetLastError();
    if (error) *error = err;
    FFV_LOG_ERROR("Could not map file %s (Win32 Error: %lu)", file_path, err);
    CloseHandle(file.h2fd);
    result = false; goto defer;
  }
  file.data = MapViewOfFile(file.h2map, FILE_MAP_READ, 0, 0, 0);
  if (!file.data) {
    DWORD err = GetLastError();
    if (error) *error = err;
    FFV_LOG_ERROR("Could not map view of file %s (Win32 Error: %lu)", file_path, err);
    CloseHandle(file.h2map);
    CloseHandle(file.h2fd);
    result = false; goto defer;
  }
#else
  file.fd = open(file_path, O_RDONLY);
  if (file.fd < 0) {
    if (error) *error = errno;
    FFV_LOG_ERROR("Could not open file %s", file_path);
    result = false; goto defer;
  }

  struct stat st;
  if (fstat(file.fd, &st) < 0) {
    if (error) *error = errno;
    FFV_LOG_ERROR("fstat(3) failed for %s", file_path);
    close(file.fd);
    result = false; goto defer;
  }
  file.len = (uint64_t)st.st_size;
  file.data = mmap(NULL, file.len, PROT_READ, MAP_PRIVATE, file.fd, 0);
  if (file.data == MAP_FAILED) {
    if (error) *error = errno;
    FFV_LOG_ERROR("mmap(3) failed for %s", file_path);
    close(file.fd);
    result = false; goto defer;
  }
#endif // _WIN32


defer:
  if (result) *out = file;
  return result;
}

FFV_DEF void ffv_close_read(FFV_File *file) {
  if (!file->data) return;

#ifdef _WIN32
  UnmapViewOfFile(file->data);
  CloseHandle(file->h2map);
  CloseHandle(file->h2fd);
#else
  munmap(file->data, file->len);
  close(file->fd);
#endif // _WIN32

  unsigned char *buf = (unsigned char*)file;
  for (size_t i = 0; i < sizeof(*file); ++i) buf[i] = 0;
}

#endif// FANTOM_FVIEW_IMPLEMENTATION
