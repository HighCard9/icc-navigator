#pragma once
#include "blp2.h"
#include "mpq_reader.h"
#include "wdbc.h"
#include "world_map_image.h"
#include "world_maps.h"
#include <filesystem>
#include <string>
#include <vector>

bool extractWowWorldMaps(const std::filesystem::path &dataDir,
                         const std::filesystem::path &outputDir,
                         std::string &error, int *extractedCount = nullptr);
bool writeWorldMapsJson(const std::filesystem::path &path,
                        const std::vector<WorldMapLayer> &layers,
                        std::string &error);
