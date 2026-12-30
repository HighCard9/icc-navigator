#pragma once
#include "blp2.h"
#include <filesystem>
#include <string>

bool loadWorldMapImage(const std::filesystem::path &path, BlpImage &out,
                       std::string &error);
bool writeWorldMapPng(const std::filesystem::path &path, const BlpImage &image,
                      std::string &error);
