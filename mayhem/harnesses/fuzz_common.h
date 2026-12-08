// Shared helpers for the SPTAG fuzz harnesses.
#pragma once
#include "inc/Core/Common.h"
#include "inc/Core/CommonDataStructure.h"
#include "inc/Helper/Logging.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

namespace sptag_fuzz {

// The library logs every parse step to stdout; a silent logger keeps fuzzing fast.
// It is installed once and never changed, so no per-input state is kept.
class NullLogger : public SPTAG::Helper::Logger {
  public:
    void Logging(const char*, SPTAG::Helper::LogLevel, const char*, int, const char*, const char*, ...) override {}
};

inline void InstallNullLogger() {
    static bool done = false;
    if (!done) {
        SPTAG::SetLogger(std::make_shared<NullLogger>());
        done = true;
    }
}

// Writes the input to a fresh file under $TMPDIR (default /tmp); returns "" on failure.
inline std::string WriteTemp(const uint8_t* data, size_t size, const char* tag) {
    const char* dir = getenv("TMPDIR");
    if (!dir || !*dir) dir = "/tmp";
    std::string path = std::string(dir) + "/sptag_" + tag + "_XXXXXX";
    int fd = mkstemp(&path[0]);
    if (fd < 0) return "";
    size_t off = 0;
    while (off < size) {
        ssize_t n = write(fd, data + off, size - off);
        if (n <= 0) { close(fd); unlink(path.c_str()); return ""; }
        off += (size_t)n;
    }
    close(fd);
    return path;
}

// Copies bytes to an exact-size heap ByteArray so ASan sees any read past the end.
inline SPTAG::ByteArray ExactCopy(const uint8_t* data, size_t size) {
    SPTAG::ByteArray a = SPTAG::ByteArray::Alloc(size);
    if (size) memcpy(a.Data(), data, size);
    return a;
}

}  // namespace sptag_fuzz
