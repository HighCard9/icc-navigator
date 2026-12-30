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
