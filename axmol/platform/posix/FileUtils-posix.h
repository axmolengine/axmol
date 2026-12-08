/****************************************************************************

Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/
#pragma once

#include "axmol/platform/FileUtils.h"

namespace ax
{

/**
 * @addtogroup platform
 * @{
 */

//! @brief  Helper class to handle file operations for POSIX-compatible platforms
class AX_DLL FileUtilsPosix : public FileUtils
{
protected:
    FileUtilsPosix() = default;

public:
    bool isDirectoryExistInternal(std::string_view dirPath) const override;
    bool createDirectories(std::string_view dirPath) const override;
    bool removeDirectory(std::string_view dirPath) const override;
    bool removeFile(std::string_view filepath) const override;
    bool renameFile(std::string_view oldfullpath, std::string_view newfullpath) const override;
    bool renameFile(std::string_view path, std::string_view oldname, std::string_view name) const override;
    int64_t getFileSize(std::string_view filepath) const override;
};

// end of platform group
/// @}

}  // namespace ax
