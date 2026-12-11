#include <archive.h>
#include <archive_entry.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {
struct Reader {
    archive *value = archive_read_new();
    Reader() {
        if (!value) throw std::runtime_error("archive_read_new failed");
        archive_read_support_filter_all(value);
    }
    ~Reader() { if (value) archive_read_free(value); }
    void open(const char *path, bool rpm) {
        const int format = rpm ? archive_read_support_format_cpio(value)
                               : archive_read_support_format_ar(value);
        if (format != ARCHIVE_OK) error("cannot enable archive format");
        if (archive_read_open_filename(value, path, 10240) != ARCHIVE_OK)
            error("cannot open input archive");
    }
    [[noreturn]] void error(const char *prefix) {
        throw std::runtime_error(std::string(prefix) + ": " +
            (archive_error_string(value) ? archive_error_string(value) : "unknown libarchive error"));
    }
};
void write_member(archive *reader, std::ofstream &out) {
    char buffer[65536];
    for (;;) {
        la_ssize_t n = archive_read_data(reader, buffer, sizeof buffer);
        if (n == 0) break;
        if (n < 0) throw std::runtime_error(archive_error_string(reader));
        out.write(buffer, n);
        if (!out) throw std::runtime_error("failed writing output");
    }
}
void list_deb(const char *input) {
    Reader reader;
    reader.open(input, false);
    archive_entry *entry = nullptr;
    while (archive_read_next_header(reader.value, &entry) == ARCHIVE_OK) {
        const char *name = archive_entry_pathname(entry);
        if (name) std::cout << name << '\n';
        archive_read_data_skip(reader.value);
    }
}
void extract_deb(const char *input, const char *wanted, const char *output) {
    Reader reader;
    reader.open(input, false);
    archive_entry *entry = nullptr;
    while (archive_read_next_header(reader.value, &entry) == ARCHIVE_OK) {
        const char *name = archive_entry_pathname(entry);
        if (name && wanted == std::string(name)) {
            std::ofstream out(output, std::ios::binary);
            if (!out) throw std::runtime_error("cannot create output file");
            write_member(reader.value, out);
            return;
        }
        archive_read_data_skip(reader.value);
    }
    throw std::runtime_error(std::string("DEB member not found: ") + wanted);
}
void cpio_to_tar(const char *input, const char *output) {
    Reader reader;
    reader.open(input, true);
    archive *writer = archive_write_new();
    if (!writer) throw std::runtime_error("archive_write_new failed");
    auto cleanup = [&] { archive_write_free(writer); };
    if (archive_write_set_format_pax_restricted(writer) != ARCHIVE_OK ||
        archive_write_open_filename(writer, output) != ARCHIVE_OK) {
        std::string message = archive_error_string(writer) ? archive_error_string(writer) : "cannot create tar";
        cleanup();
        throw std::runtime_error(message);
    }
    archive_entry *entry = nullptr;
    int status;
    while ((status = archive_read_next_header(reader.value, &entry)) == ARCHIVE_OK) {
        archive_entry *copy = archive_entry_clone(entry);
        if (!copy) { cleanup(); throw std::runtime_error("cannot clone RPM entry"); }
        int result = archive_write_header(writer, copy);
        archive_entry_free(copy);
        if (result != ARCHIVE_OK) {
            std::string message = archive_error_string(writer) ? archive_error_string(writer) : "tar header error";
            cleanup();
            throw std::runtime_error(message);
        }
        char buffer[65536];
        for (;;) {
            la_ssize_t n = archive_read_data(reader.value, buffer, sizeof buffer);
            if (n == 0) break;
            if (n < 0) {
                std::string message = archive_error_string(reader.value) ? archive_error_string(reader.value) : "RPM read error";
                cleanup();
                throw std::runtime_error(message);
            }
            if (archive_write_data(writer, buffer, n) < 0) {
                std::string message = archive_error_string(writer) ? archive_error_string(writer) : "tar write error";
                cleanup();
                throw std::runtime_error(message);
            }
        }
    }
    if (status != ARCHIVE_EOF) {
        std::string message = archive_error_string(reader.value) ? archive_error_string(reader.value) : "RPM read error";
        cleanup();
        throw std::runtime_error(message);
    }
    if (archive_write_close(writer) != ARCHIVE_OK) {
        std::string message = archive_error_string(writer) ? archive_error_string(writer) : "tar close error";
        cleanup();
        throw std::runtime_error(message);
    }
    cleanup();
}
}
int main(int argc, char **argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "deb-list") list_deb(argv[2]);
        else if (argc == 5 && std::string(argv[1]) == "deb-extract")
            extract_deb(argv[2], argv[3], argv[4]);
        else if (argc == 4 && std::string(argv[1]) == "cpio-to-tar")
            cpio_to_tar(argv[2], argv[3]);
        else {
            std::cerr << "Usage: bnd-archive deb-list FILE | deb-extract FILE MEMBER OUTPUT | cpio-to-tar FILE OUTPUT\n";
            return 2;
        }
    } catch (const std::exception &e) {
        std::cerr << "bnd-archive: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
