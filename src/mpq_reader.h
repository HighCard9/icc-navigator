// SPDX-License-Identifier: CPAL-1.0
// The contents of this file are subject to the Common Public Attribution License Version 1.0
// (the "License"); you may not use this file except in compliance with the License. You may
// obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
// The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
// been added to cover use of software over a computer network and provide for limited
// attribution for the Original Developer. In addition, Exhibit A has been modified to be
// consistent with Exhibit B.
// Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
// ANY KIND, either express or implied. See the License for the specific language governing
// rights and limitations under the License.
// The Original Code is ICC Navigator and RouteForge, including their original build scripts and
// tests.
// The Initial Developer and Original Developer is HighCard9.
// All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

class MpqArchive {
public:
  MpqArchive() = default;
  ~MpqArchive();
  MpqArchive(const MpqArchive &) = delete;
  MpqArchive &operator=(const MpqArchive &) = delete;
  MpqArchive(MpqArchive &&other) noexcept;
  MpqArchive &operator=(MpqArchive &&other) noexcept;
  bool open(const std::filesystem::path &path, std::string &error);
  void close();
  bool isOpen() const { return file_ != nullptr; }
  bool readFile(const std::string &name, std::vector<unsigned char> &out,
                std::string &error) const;
  const std::filesystem::path &path() const { return path_; }

private:
  struct HashEntry {
    uint32_t hashA = 0, hashB = 0, blockIndex = 0xFFFFFFFFu;
    uint16_t locale = 0, platform = 0;
  };
  struct BlockEntry {
    uint32_t filePos = 0, compressedSize = 0, fileSize = 0, flags = 0;
  };
  FILE *file_ = nullptr;
  std::filesystem::path path_;
  uint64_t archiveOffset_ = 0;
  uint16_t sectorShift_ = 3;
  std::vector<HashEntry> hashes_;
  std::vector<BlockEntry> blocks_;
};

class MpqChain {
public:
  bool openDataDirectory(const std::filesystem::path &dataDir,
                         std::string &error);
  bool readFile(const std::string &name, std::vector<unsigned char> &out,
                std::string &error) const;
  size_t archiveCount() const { return archives_.size(); }

private:
  std::vector<MpqArchive> archives_;
};

bool writeSyntheticMpq(const std::filesystem::path &path,
                       const std::string &internalName,
                       const std::vector<unsigned char> &bytes,
                       std::string &error);
bool writeSyntheticMpqFiles(
    const std::filesystem::path &path,
    const std::vector<std::pair<std::string, std::vector<unsigned char>>> &files,
    std::string &error);
