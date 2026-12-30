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
#include "mpq_reader.h"
extern "C" {
#include "../vendor/blast/blast.h"
}
#ifdef local
#undef local
#endif
#include "../vendor/bzip2/bzlib.h"
#include "../vendor/miniz/miniz.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
uint32_t cryptTable[0x500];
bool cryptReady = false;

void initCryptTable() {
  if (cryptReady)
    return;
  uint32_t seed = 0x00100001;
  for (uint32_t i = 0; i < 0x100; ++i) {
    for (uint32_t j = 0, idx = i; j < 5; ++j, idx += 0x100) {
      seed = (seed * 125 + 3) % 0x2AAAAB;
      uint32_t temp1 = (seed & 0xFFFF) << 16;
      seed = (seed * 125 + 3) % 0x2AAAAB;
      cryptTable[idx] = temp1 | (seed & 0xFFFF);
    }
  }
  cryptReady = true;
}

uint32_t hashString(const std::string &name, uint32_t hashType) {
  initCryptTable();
  uint32_t seed1 = 0x7FED7FED, seed2 = 0xEEEEEEEE;
  for (unsigned char raw : name) {
    unsigned char ch = raw == '/' ? '\\' : raw;
    ch = (unsigned char)std::toupper(ch);
    seed1 = cryptTable[(hashType << 8) + ch] ^ (seed1 + seed2);
    seed2 = ch + seed1 + seed2 + (seed2 << 5) + 3;
  }
  return seed1;
}

void decryptBlock(uint32_t *data, size_t count, uint32_t key) {
  initCryptTable();
  uint32_t seed = 0xEEEEEEEE;
  for (size_t i = 0; i < count; ++i) {
    seed += cryptTable[0x400 + (key & 0xFF)];
    uint32_t value = data[i] ^ (key + seed);
    data[i] = value;
    key = ((~key << 0x15) + 0x11111111) | (key >> 0x0B);
    seed = value + seed + (seed << 5) + 3;
  }
}

void encryptBlock(uint32_t *data, size_t count, uint32_t key) {
  initCryptTable();
  uint32_t seed = 0xEEEEEEEE;
  for (size_t i = 0; i < count; ++i) {
    seed += cryptTable[0x400 + (key & 0xFF)];
    uint32_t value = data[i];
    data[i] = value ^ (key + seed);
    key = ((~key << 0x15) + 0x11111111) | (key >> 0x0B);
    seed = value + seed + (seed << 5) + 3;
  }
}

uint32_t fileKey(const std::string &name, uint32_t filePos, uint32_t fileSize,
                 uint32_t flags) {
  std::string base = name;
  auto slash = base.find_last_of("\\/");
  if (slash != std::string::npos)
    base = base.substr(slash + 1);
  uint32_t key = hashString(base, 3);
  if (flags & 0x00020000)
    key = (key + filePos) ^ fileSize;
  return key;
}

bool readAt(FILE *f, uint64_t offset, void *dst, size_t n) {
  if (std::fseek(f, static_cast<long>(offset), SEEK_SET) != 0)
    return false;
  return std::fread(dst, 1, n, f) == n;
}

uint32_t u32(const unsigned char *p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
uint16_t u16(const unsigned char *p) {
  uint16_t v;
  std::memcpy(&v, p, 2);
  return v;
}

unsigned blastIn(void *how, unsigned char **buf) {
  auto *state = static_cast<std::pair<const unsigned char *, size_t> *>(how);
  *buf = const_cast<unsigned char *>(state->first);
  unsigned n = unsigned(state->second);
  state->second = 0;
  return n;
}
int blastOut(void *how, unsigned char *buf, unsigned len) {
  auto *out = static_cast<std::vector<unsigned char> *>(how);
  out->insert(out->end(), buf, buf + len);
  return 0;
}

bool explodePkware(const unsigned char *in, size_t inSize,
                   std::vector<unsigned char> &out) {
  out.clear();
  std::pair<const unsigned char *, size_t> src{in, inSize};
  return blast(blastIn, &src, blastOut, &out, nullptr, nullptr) == 0;
}

bool inflateZlib(const unsigned char *in, size_t inSize, size_t expected,
                 std::vector<unsigned char> &out) {
  out.assign(expected ? expected : inSize * 4 + 64, 0);
  mz_ulong destLen = mz_ulong(out.size());
  int rc = mz_uncompress(out.data(), &destLen, in, mz_ulong(inSize));
  if (rc != MZ_OK) {
    out.assign(std::max(expected * 2, inSize * 8 + 64), 0);
    destLen = mz_ulong(out.size());
    rc = mz_uncompress(out.data(), &destLen, in, mz_ulong(inSize));
  }
  if (rc != MZ_OK)
    return false;
  out.resize(destLen);
  return true;
}

bool inflateBzip2(const unsigned char *in, size_t inSize, size_t expected,
                  std::vector<unsigned char> &out) {
  unsigned destLen = unsigned(expected ? expected : inSize * 8 + 64);
  out.assign(destLen, 0);
  int rc = BZ2_bzBuffToBuffDecompress(reinterpret_cast<char *>(out.data()),
                                      &destLen, const_cast<char *>(
                                                    reinterpret_cast<const char *>(in)),
                                      unsigned(inSize), 0, 0);
  if (rc != BZ_OK)
    return false;
  out.resize(destLen);
  return true;
}

bool decompressSector(const std::vector<unsigned char> &in, uint32_t expected,
                      uint32_t flags, std::vector<unsigned char> &out) {
  if (in.size() >= expected || !(flags & (0x00000100 | 0x00000200))) {
    out = in;
    if (expected && out.size() > expected)
      out.resize(expected);
    return !expected || out.size() == expected || in.size() == expected;
  }
  if (flags & 0x00000100 && !(flags & 0x00000200))
    return explodePkware(in.data(), in.size(), out);
  if (in.empty())
    return false;
  const unsigned char mask = in[0];
  const unsigned char *payload = in.data() + 1;
  size_t payloadSize = in.size() - 1;
  std::vector<unsigned char> current(payload, payload + payloadSize);
  std::vector<unsigned char> next;
  if (mask & 0x10) {
    if (!inflateBzip2(current.data(), current.size(), expected, next))
      return false;
    current.swap(next);
  }
  if (mask & 0x02) {
    if (!inflateZlib(current.data(), current.size(), expected, next))
      return false;
    current.swap(next);
  }
  if (mask & 0x08) {
    if (!explodePkware(current.data(), current.size(), next))
      return false;
    current.swap(next);
  }
  out.swap(current);
  return expected == 0 || out.size() == expected;
}

std::string normalizeMpqName(std::string name) {
  for (char &c : name)
    if (c == '/')
      c = '\\';
  return name;
}
} // namespace

MpqArchive::~MpqArchive() { close(); }

MpqArchive::MpqArchive(MpqArchive &&other) noexcept { *this = std::move(other); }

MpqArchive &MpqArchive::operator=(MpqArchive &&other) noexcept {
  if (this == &other)
    return *this;
  close();
  file_ = other.file_;
  path_ = std::move(other.path_);
  archiveOffset_ = other.archiveOffset_;
  sectorShift_ = other.sectorShift_;
  hashes_ = std::move(other.hashes_);
  blocks_ = std::move(other.blocks_);
  other.file_ = nullptr;
  return *this;
}

void MpqArchive::close() {
  if (file_)
    std::fclose(file_);
  file_ = nullptr;
  hashes_.clear();
  blocks_.clear();
}

bool MpqArchive::open(const std::filesystem::path &path, std::string &error) {
  close();
  path_ = path;
#ifdef _WIN32
  file_ = _wfopen(path.wstring().c_str(), L"rb");
#else
  file_ = std::fopen(path.string().c_str(), "rb");
#endif
  if (!file_) {
    error = "Could not open " + path.string();
    return false;
  }
  unsigned char header[208]{};
  uint64_t offset = 0;
  bool found = false;
  for (int i = 0; i < 16; ++i) {
    if (!readAt(file_, offset, header, 32))
      break;
    if (std::memcmp(header, "MPQ\x1a", 4) == 0) {
      found = true;
      break;
    }
    offset += 512;
  }
  if (!found) {
    error = path.filename().string() + " is not an MPQ archive";
    close();
    return false;
  }
  archiveOffset_ = offset;
  const uint32_t headerSize = u32(header + 4);
  const uint16_t version = u16(header + 12);
  sectorShift_ = u16(header + 14);
  uint32_t hashPos = u32(header + 16);
  uint32_t blockPos = u32(header + 20);
  const uint32_t hashCount = u32(header + 24);
  const uint32_t blockCount = u32(header + 28);
  uint64_t hashPos64 = hashPos, blockPos64 = blockPos;
  if (version >= 1 && headerSize >= 44) {
    if (!readAt(file_, offset, header, 44)) {
      error = "Truncated MPQ v2 header";
      close();
      return false;
    }
    hashPos64 |= uint64_t(u16(header + 40)) << 32;
    blockPos64 |= uint64_t(u16(header + 42)) << 32;
  }
  if (hashCount == 0 || blockCount == 0 || hashCount > 1u << 20 ||
      blockCount > 1u << 20) {
    error = "MPQ hash/block table size is invalid";
    close();
    return false;
  }
  std::vector<unsigned char> hashBytes(size_t(hashCount) * 16);
  std::vector<unsigned char> blockBytes(size_t(blockCount) * 16);
  if (!readAt(file_, offset + hashPos64, hashBytes.data(), hashBytes.size()) ||
      !readAt(file_, offset + blockPos64, blockBytes.data(),
              blockBytes.size())) {
    error = "Could not read MPQ tables";
    close();
    return false;
  }
  decryptBlock(reinterpret_cast<uint32_t *>(hashBytes.data()),
               hashBytes.size() / 4, hashString("(hash table)", 3));
  decryptBlock(reinterpret_cast<uint32_t *>(blockBytes.data()),
               blockBytes.size() / 4, hashString("(block table)", 3));
  hashes_.resize(hashCount);
  blocks_.resize(blockCount);
  for (uint32_t i = 0; i < hashCount; ++i) {
    const unsigned char *p = hashBytes.data() + i * 16;
    hashes_[i].hashA = u32(p);
    hashes_[i].hashB = u32(p + 4);
    hashes_[i].locale = u16(p + 8);
    hashes_[i].platform = u16(p + 10);
    hashes_[i].blockIndex = u32(p + 12);
  }
  for (uint32_t i = 0; i < blockCount; ++i) {
    const unsigned char *p = blockBytes.data() + i * 16;
    blocks_[i].filePos = u32(p);
    blocks_[i].compressedSize = u32(p + 4);
    blocks_[i].fileSize = u32(p + 8);
    blocks_[i].flags = u32(p + 12);
  }
  return true;
}

bool MpqArchive::readFile(const std::string &rawName,
                          std::vector<unsigned char> &out,
                          std::string &error) const {
  out.clear();
  if (!file_) {
    error = "MPQ is not open";
    return false;
  }
  const std::string name = normalizeMpqName(rawName);
  const uint32_t hashA = hashString(name, 1);
  const uint32_t hashB = hashString(name, 2);
  const uint32_t mask = uint32_t(hashes_.size() - 1);
  uint32_t index = hashString(name, 0) & mask;
  const uint32_t start = index;
  const BlockEntry *block = nullptr;
  do {
    const auto &entry = hashes_[index];
    if (entry.blockIndex == 0xFFFFFFFFu)
      break;
    if (entry.blockIndex != 0xFFFFFFFEu && entry.hashA == hashA &&
        entry.hashB == hashB && entry.blockIndex < blocks_.size()) {
      block = &blocks_[entry.blockIndex];
      break;
    }
    index = (index + 1) & mask;
  } while (index != start);
  if (!block || !(block->flags & 0x80000000u) || block->fileSize == 0) {
    error = name + " was not found";
    return false;
  }
  const uint64_t fileOff = archiveOffset_ + block->filePos;
  std::vector<unsigned char> packed(block->compressedSize);
  if (!readAt(file_, fileOff, packed.data(), packed.size())) {
    error = "Could not read " + name;
    return false;
  }
  const uint32_t key =
      (block->flags & 0x00010000)
          ? fileKey(name, block->filePos, block->fileSize, block->flags)
          : 0;
  const uint32_t sectorSize = 512u << sectorShift_;
  if (block->flags & 0x01000000) {
    if (key) {
      packed.resize((packed.size() + 3) & ~size_t(3));
      decryptBlock(reinterpret_cast<uint32_t *>(packed.data()),
                   packed.size() / 4, key);
      packed.resize(block->compressedSize);
    }
    if (!decompressSector(packed, block->fileSize, block->flags, out)) {
      error = "Could not decompress " + name;
      return false;
    }
    return true;
  }
  const uint32_t sectorCount =
      (block->fileSize + sectorSize - 1) / sectorSize;
  const bool crc = (block->flags & 0x04000000) != 0;
  const uint32_t tableEntries = sectorCount + 1 + (crc ? 1 : 0);
  if (packed.size() < tableEntries * 4) {
    error = name + " sector table is truncated";
    return false;
  }
  std::vector<uint32_t> table(tableEntries);
  std::memcpy(table.data(), packed.data(), tableEntries * 4);
  if (key)
    decryptBlock(table.data(), table.size(), key - 1);
  out.reserve(block->fileSize);
  for (uint32_t s = 0; s < sectorCount; ++s) {
    const uint32_t begin = table[s];
    const uint32_t end = table[s + 1];
    if (end < begin || end > packed.size()) {
      error = name + " sector range is invalid";
      return false;
    }
    std::vector<unsigned char> sector(packed.begin() + begin,
                                      packed.begin() + end);
    if (key) {
      const size_t padded = (sector.size() + 3) & ~size_t(3);
      sector.resize(padded);
      decryptBlock(reinterpret_cast<uint32_t *>(sector.data()),
                   sector.size() / 4, key + s);
      sector.resize(end - begin);
    }
    const uint32_t expect =
        std::min(sectorSize, block->fileSize - s * sectorSize);
    std::vector<unsigned char> decoded;
    if (!decompressSector(sector, expect, block->flags, decoded)) {
      error = "Could not decompress a sector of " + name;
      return false;
    }
    out.insert(out.end(), decoded.begin(), decoded.end());
  }
  if (out.size() > block->fileSize)
    out.resize(block->fileSize);
  return out.size() == block->fileSize;
}

namespace {
int archivePriority(const std::string &filename) {
  std::string n = filename;
  for (char &c : n)
    c = char(std::tolower((unsigned char)c));
  static const char *order[] = {
      "common.mpq",          "common-2.mpq",        "expansion.mpq",
      "lichking.mpq",        "patch.mpq",           "patch-2.mpq",
      "patch-3.mpq",         "locale-enus.mpq",     "locale-engb.mpq",
      "expansion-locale-enus.mpq", "lichking-locale-enus.mpq",
      "expansion-locale-engb.mpq", "lichking-locale-engb.mpq",
      "patch-enus.mpq",      "patch-engb.mpq",      "patch-enus-2.mpq",
      "patch-engb-2.mpq",    "patch-enus-3.mpq",    "patch-engb-3.mpq"};
  for (int i = 0; i < int(sizeof(order) / sizeof(order[0])); ++i)
    if (n == order[i])
      return i;
  if (n.rfind("patch", 0) == 0)
    return 100;
  return 50;
}

void collectMpqs(const std::filesystem::path &dir,
                 std::vector<std::filesystem::path> &out) {
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec))
    return;
  for (auto it = std::filesystem::directory_iterator(dir, ec);
       !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    auto ext = it->path().extension().string();
    for (char &c : ext)
      c = char(std::tolower((unsigned char)c));
    if (ext == ".mpq")
      out.push_back(it->path());
  }
}
} // namespace

bool MpqChain::openDataDirectory(const std::filesystem::path &dataDir,
                                 std::string &error) {
  archives_.clear();
  std::filesystem::path root = dataDir;
  std::error_code ec;
  if (std::filesystem::is_directory(root / "Data", ec))
    root /= "Data";
  std::vector<std::filesystem::path> files;
  collectMpqs(root, files);
  for (auto it = std::filesystem::directory_iterator(root, ec);
       !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    if (it->is_directory())
      collectMpqs(it->path(), files);
  }
  if (files.empty()) {
    error = "No MPQ archives found in " + root.string();
    return false;
  }
  std::sort(files.begin(), files.end(),
            [](const std::filesystem::path &a, const std::filesystem::path &b) {
              const int pa = archivePriority(a.filename().string());
              const int pb = archivePriority(b.filename().string());
              if (pa != pb)
                return pa < pb;
              return a.filename().string() < b.filename().string();
            });
  for (const auto &file : files) {
    MpqArchive archive;
    std::string openError;
    if (archive.open(file, openError))
      archives_.push_back(std::move(archive));
  }
  if (archives_.empty()) {
    error = "MPQ archives were found but none could be opened";
    return false;
  }
  return true;
}

bool MpqChain::readFile(const std::string &name, std::vector<unsigned char> &out,
                        std::string &error) const {
  for (auto it = archives_.rbegin(); it != archives_.rend(); ++it) {
    std::string fileError;
    if (it->readFile(name, out, fileError))
      return true;
  }
  error = name + " was not found in the MPQ patch chain";
  return false;
}

bool writeSyntheticMpqFiles(
    const std::filesystem::path &path,
    const std::vector<std::pair<std::string, std::vector<unsigned char>>> &files,
    std::string &error) {
  if (files.empty()) {
    error = "Synthetic MPQ needs at least one file";
    return false;
  }
  initCryptTable();
  uint32_t hashCount = 16;
  while (hashCount < files.size() * 2)
    hashCount *= 2;
  const uint32_t blockCount = uint32_t(files.size());
  const uint32_t headerSize = 32;
  const uint32_t hashPos = headerSize;
  const uint32_t blockPos = hashPos + hashCount * 16;
  uint32_t filePos = blockPos + blockCount * 16;
  std::vector<unsigned char> hashBytes(hashCount * 16, 0xFF);
  std::vector<uint32_t> blocks;
  blocks.reserve(files.size() * 4);
  std::vector<unsigned char> payload;
  for (uint32_t i = 0; i < blockCount; ++i) {
    const auto &bytes = files[i].second;
    blocks.push_back(filePos);
    blocks.push_back(uint32_t(bytes.size()));
    blocks.push_back(uint32_t(bytes.size()));
    blocks.push_back(0x80000000u | 0x01000000u);
    const std::string name = normalizeMpqName(files[i].first);
    uint32_t slot = hashString(name, 0) & (hashCount - 1);
    const uint32_t start = slot;
    bool placed = false;
    do {
      unsigned char *entry = hashBytes.data() + slot * 16;
      uint32_t existing = 0;
      std::memcpy(&existing, entry + 12, 4);
      if (existing == 0xFFFFFFFFu) {
        const uint32_t hashA = hashString(name, 1), hashB = hashString(name, 2);
        std::memcpy(entry + 0, &hashA, 4);
        std::memcpy(entry + 4, &hashB, 4);
        uint16_t zero = 0;
        std::memcpy(entry + 8, &zero, 2);
        std::memcpy(entry + 10, &zero, 2);
        std::memcpy(entry + 12, &i, 4);
        placed = true;
        break;
      }
      slot = (slot + 1) & (hashCount - 1);
    } while (slot != start);
    if (!placed) {
      error = "Synthetic MPQ hash table is full";
      return false;
    }
    payload.insert(payload.end(), bytes.begin(), bytes.end());
    filePos += uint32_t(bytes.size());
  }
  const uint32_t archiveSize = filePos;
  encryptBlock(reinterpret_cast<uint32_t *>(hashBytes.data()),
               hashBytes.size() / 4, hashString("(hash table)", 3));
  encryptBlock(blocks.data(), blocks.size(), hashString("(block table)", 3));
  std::filesystem::create_directories(path.parent_path());
  FILE *f = std::fopen(path.string().c_str(), "wb");
  if (!f) {
    error = "Could not write synthetic MPQ";
    return false;
  }
  unsigned char header[32]{};
  std::memcpy(header, "MPQ\x1a", 4);
  std::memcpy(header + 4, &headerSize, 4);
  std::memcpy(header + 8, &archiveSize, 4);
  uint16_t version = 0, shift = 3;
  std::memcpy(header + 12, &version, 2);
  std::memcpy(header + 14, &shift, 2);
  std::memcpy(header + 16, &hashPos, 4);
  std::memcpy(header + 20, &blockPos, 4);
  std::memcpy(header + 24, &hashCount, 4);
  std::memcpy(header + 28, &blockCount, 4);
  bool ok = std::fwrite(header, 1, 32, f) == 32 &&
            std::fwrite(hashBytes.data(), 1, hashBytes.size(), f) ==
                hashBytes.size() &&
            std::fwrite(blocks.data(), 4, blocks.size(), f) == blocks.size() &&
            std::fwrite(payload.data(), 1, payload.size(), f) == payload.size();
  std::fclose(f);
  if (!ok) {
    error = "Failed writing synthetic MPQ bytes";
    return false;
  }
  return true;
}

bool writeSyntheticMpq(const std::filesystem::path &path,
                       const std::string &internalName,
                       const std::vector<unsigned char> &bytes,
                       std::string &error) {
  return writeSyntheticMpqFiles(path, {{internalName, bytes}}, error);
}
