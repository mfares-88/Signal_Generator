// platform/esp/sg_platform/fs_info.h - the mounted file system, for the compatibility getters
// LittleFS.mountpoint / totalBytes / usedBytes (plan 21 §6.4). Defined by the file-system binding
// in the build: fs_littlefs.cpp, or fs_none.cpp under cut C-FS. Task context only.
#pragma once

#include <stddef.h>

// "/littlefs" once initLittleFS() has mounted the partition; nullptr before and after a failure.
const char* fsMountpoint();
// Partition size and bytes in use (0 when not mounted or the query fails).
size_t fsTotalBytes();
size_t fsUsedBytes();
