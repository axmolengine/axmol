/****************************************************************************

Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#include "axmol/platform/posix/FileUtils-posix.h"

#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <stdio.h>

// android doesn't have ftw.h and tvos doesn't support nftw
#if (AX_TARGET_PLATFORM != AX_PLATFORM_ANDROID) && !defined(AX_TARGET_OS_TVOS)
#    include <ftw.h>
#else
#    include "axmol/tlx/filesystem.hpp"
#endif

#include "axmol/base/Macros.h"
#include "axmol/base/Logging.h"
#include "axmol/tlx/split.hpp"

namespace ax
{

bool FileUtilsPosix::isDirectoryExistInternal(std::string_view dirPath) const
{
    struct stat st;
    if (stat(dirPath.data(), &st) == 0)
    {
        return S_ISDIR(st.st_mode);
    }
    return false;
}

bool FileUtilsPosix::createDirectories(std::string_view path) const
{
    AXASSERT(!path.empty(), "Invalid path");

    if (isDirectoryExist(path))
        return true;

    bool fail{false};
    std::string mpath{path};
    tlx::split_path(&mpath.front(), [](char* ptr) { return *ptr != '\0'; }, [&fail](const char* subpath) {
        struct stat st;
        if (stat(subpath, &st) != 0)
        {
            int ret = mkdir(subpath, S_IRWXU | S_IRWXG | S_IRWXO);
            if (ret != 0 && (errno != EEXIST))
                fail = true;
        }
        else
            fail = !S_ISDIR(st.st_mode);

        return fail;
    });

    return !fail;
}

namespace
{
#if (AX_TARGET_PLATFORM != AX_PLATFORM_ANDROID) && !defined(AX_TARGET_OS_TVOS)
int unlink_cb(const char* fpath, const struct stat* sb, int typeflag, struct FTW* ftwbuf)
{
    int rv = ::remove(fpath);

    if (rv)
        ::perror(fpath);

    return rv;
}
#endif
}  // namespace

bool FileUtilsPosix::removeDirectory(std::string_view path) const
{
#if (AX_TARGET_PLATFORM != AX_PLATFORM_ANDROID) && !defined(AX_TARGET_OS_TVOS)
    return ::nftw(path.data(), unlink_cb, 64, FTW_DEPTH | FTW_PHYS) != -1;
#else
    std::error_code ec;
    auto n = stdfs::remove_all(path, ec);
    return !ec && n > 0;
#endif
}

bool FileUtilsPosix::removeFile(std::string_view path) const
{
    return ::remove(path.data()) == 0;
}

bool FileUtilsPosix::renameFile(std::string_view oldfullpath, std::string_view newfullpath) const
{
    AXASSERT(!oldfullpath.empty(), "Invalid path");
    AXASSERT(!newfullpath.empty(), "Invalid path");

    int errorCode = ::rename(oldfullpath.data(), newfullpath.data());

    if (0 != errorCode)
    {
        AXLOGE("Fail to rename file {} to {} !Error code is {}", oldfullpath, newfullpath, errorCode);
        return false;
    }
    return true;
}

bool FileUtilsPosix::renameFile(std::string_view path, std::string_view oldname, std::string_view name) const
{
    AXASSERT(!path.empty(), "Invalid path");
    std::string oldPath{path};
    oldPath += oldname;
    std::string newPath{path};
    newPath += name;

    return this->renameFile(oldPath, newPath);
}

int64_t FileUtilsPosix::getFileSize(std::string_view filepath) const
{
    AXASSERT(!filepath.empty(), "Invalid path");

    std::string_view path;
    std::string fullpath;
    if (!isAbsolutePath(filepath))
    {
        fullpath = fullPathForFilename(filepath);
        if (fullpath.empty())
            return -1;
        path = fullpath;
    }
    else
        path = filepath;

    struct stat info;
    // Get data associated with "crt_stat.c":
    int result = ::stat(path.data(), &info);

    // Check if statistics are valid:
    if (result != 0)
    {
        // Failed
        return -1;
    }
    else
    {
        return info.st_size;
    }
}

}  // namespace ax
