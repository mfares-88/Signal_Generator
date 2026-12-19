// sim/device/sysio.h - the operating-system calls of the simulator, kept out of the files that include the
// link headers. It began as a workaround: <unistd.h> declares a global function `link`, which collided with the
// core's namespace `link`. The namespace is now `linkp` (ruling R-L5), so the collision is gone; the split is kept
// because it also keeps the OS headers out of the protocol files.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>

namespace simdev {
namespace sys {

int  pid();
void installSignals();                    // SIGTERM and SIGINT set the stop flag; SIGPIPE is ignored
bool stopRequested();
void closeFd(int fd);
long readFd(int fd, void* dst, size_t n);

bool fileSize(const char* path, uint32_t* out, bool* missing);       // false: a failure other than "no such file"
bool readAt(const char* path, uint32_t off, uint8_t* dst, uint32_t n);
bool appendTo(const char* path, const uint8_t* src, uint32_t n);
bool syncFile(const char* path);
bool truncateFile(const char* path, uint32_t size);                  // creates a missing file
bool renameFile(const char* from, const char* to);
void removeFile(const char* path);
bool copyFile(const char* from, const char* to);                     // data is synced
bool emptyFile(const char* path);                                    // create or truncate to zero
bool flipMiddleByte(const char* path, std::string* err);
std::string makeTemp(const char* dir);                               // an empty private file, its path

}  // namespace sys
}  // namespace simdev
