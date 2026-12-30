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
#include "terrain.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <limits>

using namespace spatial;
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
static void put(Bytes &b, size_t i, uint32_t n, unsigned width = 4) {
  for (unsigned j = 0; j < width; ++j)
    b.at(i+j) = uint8_t(n >> (j*8));
}
static void real(Bytes &b, size_t i, float z) {
  uint32_t bits;
  std::memcpy(&bits,&z,4);
  put(b,i,bits);
}
static void tag(Bytes &b, size_t i, const char *s) {
  std::copy_n(s,4,b.begin()+i);
}
static Bytes makeTile(int encoding) {
  const size_t stride = encoding == 1 ? 0 : encoding == 2 ? 2 : encoding == 4 ? 1 : 4;
  const size_t values = 129*129 + 128*128;
  Bytes b(60 + stride*values);
  tag(b,0,"MAPS"); put(b,4,10); put(b,8,12340);
  put(b,20,44); put(b,24,b.size()-44);
  tag(b,44,"MHGT"); put(b,48,encoding);
  real(b,52,-40.f);
  real(b,56,215.f);
  if (stride) {
    auto set = [&](size_t i, unsigned z) {
      if (stride == 4) real(b,60+i*stride,float(z)-40.f);
      else put(b,60+i*stride,z*(stride == 1 ? 1 : 257),stride);
    };
    set(10*129+20,10);
    set(11*129+20,20);
    set(10*129+21,30);
    set(11*129+21,40);
    set(129*129 + 10*128+20,100);
  }
  return b;
}
static void writeFile(const fs::path &path, const Bytes &b) {
  std::ofstream f(path,std::ios::binary);
  f.write(reinterpret_cast<const char*>(b.data()),b.size());
  assert(f);
}
int main() {
  auto flat = TerrainTile::decode(makeTile(1));
  assert(flat && flat->at(127.5,4).z == -40);
  assert(!flat->at(-1,1).known && !flat->at(128,1).known);
  for (int mode : {0,2,4}) {
    auto tile = TerrainTile::decode(makeTile(mode));
    assert(tile && tile->at(10,20).z == -30);
    assert(tile->at(10.5,20.5).z == 60);
    assert(tile->at(10.,20.5).z == -20);
    assert(tile->at(10.5,20.).z == -25);
    assert(tile->at(10.25,20.5).z == 20);
    assert(tile->at(10.75,20.5).z == 25);
    assert(tile->at(10.5,20.25).z == 17.5);
    assert(tile->at(10.5,20.75).z == 27.5);
  }
  auto b = makeTile(1);
  b.resize(60+16+768+24+512);
  put(b,28,60); put(b,32,16+768+24);
  tag(b,60,"MLIQ");
  b[68]=20; b[69]=10; b[70]=3; b[71]=2;
  b[76+512+18]=1;
  real(b,76+768+16,21.f);
  put(b,36,b.size()-512); put(b,40,512);
  put(b,b.size()-512+2*18,1u<<6,2);
  auto tile = TerrainTile::decode(b);
  assert(tile && tile->at(10,20).hole && !tile->at(20,10).hole);
  assert(!tile->at(10,22).hole);
  assert(tile->at(11,21).liquid && tile->at(11,21).water == 21.f);
  assert(!tile->at(21,11).liquid && !tile->at(9,20).liquid);
  auto bad = b;
  put(bad,20,0xffffffffu);
  assert(!TerrainTile::decode(bad));
  bad = b;
  bad.resize(b.size()-1);
  assert(!TerrainTile::decode(bad));
  bad = b;
  real(bad,52,std::numeric_limits<float>::quiet_NaN());
  assert(!TerrainTile::decode(bad));
  bad = b;
  put(bad,4,11);
  assert(!TerrainTile::decode(bad));

  auto dir = fs::temp_directory_path() / ("icc-tile-" +
      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!fs::create_directory(dir)) return 1;
  writeFile(dir/"5712224.map",makeTile(2));
  writeFile(dir/"5712324.map",bad);
  {
    Terrain world;
    const float x = (32-22-10.5/128)*1600/3;
    const float y = (32-24-20.5/128)*1600/3;
    assert(!world.enabled());
    world.configure(dir,571);
    assert(world.enabled() && !world.sample(x,y).known);
    world.prewarm(x,y);
    auto wait = [&](float px, float py) {
      for (int n=0; n<2000 && world.status(px,py)==TileStatus::Loading; ++n)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      return world.status(px,py);
    };
    assert(wait(x,y)==TileStatus::Ready);
    assert(std::abs(world.sample(x,y).z-60.f)<.03f);
    assert(wait(x-533.f,y)==TileStatus::Invalid);
    assert(wait(x+533.f,y)==TileStatus::Missing);
    world.prewarm(0,0);
    world.configure(dir,0);
    world.prewarm(x,y);
    assert(wait(x,y)==TileStatus::Missing && !world.sample(x,y).known);
  }
  fs::remove_all(dir);
  std::cout << "PASS: MAPS v10 heights, interpolation, liquid, holes, bad data, tile axes, async reload\n";
}
