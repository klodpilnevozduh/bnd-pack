#pragma once

// Prefer the distribution's headers. The fallback covers only the stable
// libarchive 3 reader ABI used here, for builds with just the runtime package.
#if __has_include(<archive.h>) && __has_include(<archive_entry.h>)
#include <archive.h>
#include <archive_entry.h>
#else
#include <cstddef>
#include <cstdint>
#include <sys/types.h>

extern "C" {
struct archive;
struct archive_entry;
archive *archive_read_new();
int archive_read_support_filter_gzip(archive *);
int archive_read_support_filter_xz(archive *);
int archive_read_support_filter_zstd(archive *);
int archive_read_support_format_tar(archive *);
int archive_read_open_fd(archive *, int, std::size_t);
int archive_read_next_header(archive *, archive_entry **);
ssize_t archive_read_data(archive *, void *, std::size_t);
int archive_read_free(archive *);
const char *archive_error_string(archive *);
const char *archive_entry_pathname(archive_entry *);
const char *archive_entry_hardlink(archive_entry *);
const char *archive_entry_symlink(archive_entry *);
mode_t archive_entry_filetype(archive_entry *);
mode_t archive_entry_perm(archive_entry *);
std::int64_t archive_entry_size(archive_entry *);
}
inline constexpr int ARCHIVE_OK = 0;
inline constexpr int ARCHIVE_EOF = 1;
inline constexpr int ARCHIVE_WARN = -20;
#endif
