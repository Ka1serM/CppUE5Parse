#pragma once

#include <memory>

#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Core/Versions.h"
#include "CppUE5Parse/IO/FileSource.h"

namespace ue5parse {

//! Games that encrypt whole container files with Theia when a .meta file is next to them.
bool hasTheiaEncryption(EGame game);
//! Theia encrypts a file in pages of 64 KiB with a BLAKE3 key stream; the .meta file holds the master key and a key for each page.
Result<std::unique_ptr<FileSource>> openTheiaSource(std::unique_ptr<FileSource> encrypted, const FileSource& meta, EGame game);

}
