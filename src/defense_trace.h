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
#include <filesystem>
#include <chrono>
#include <fstream>
#include <sstream>
#include <deque>
#include <string>
#include <cstdint>

class DefenseTrace {
  std::filesystem::path path;
  std::ofstream file;
  std::deque<std::string> recent;
  uint64_t run=0,seq=0,errors=0,pid=0,part=0;
  static std::string quote(const std::string& s){
    std::string out="\"";
    for(unsigned char c:s){
      if(c<32){out+=' ';continue;}
      if(c=='"'||c=='\\')out+='\\';
      out+=char(c);
    }
    return out+'"';
  }
  void open(){
    if(file.is_open())file.close();
    file.clear();
    file.open(path/("combat-"+std::to_string(run)+"-"+std::to_string(pid)+"-"+std::to_string(part)+".jsonl"),std::ios::app);
  }
public:
  void start(const std::filesystem::path& dir,uint64_t time,uint64_t client,const std::string& version){
    path=dir;run=time;pid=client;part=0;
    std::error_code ec;std::filesystem::create_directories(path,ec);
    open();record(time,"run",version);
  }
  void record(uint64_t t,const std::string& kind,const std::string& detail){
    if(!run)return;
    auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::ostringstream r;
    r<<"{\"seq\":"<<++seq<<",\"run\":"<<run<<",\"pid\":"<<pid<<",\"utc_ms\":"<<ms
     <<",\"tick_ms\":"<<t<<",\"kind\":"<<quote(kind)<<",\"detail\":"<<quote(detail)<<"}";
    recent.push_back(r.str());
    if(recent.size()>512)recent.pop_front();
    if(file&&file.tellp()>=std::streamoff(4194304)){++part;open();}
    file<<recent.back()<<'\n';file.flush();
    if(!file)++errors;
  }
  void exportTo(std::ostream& out)const{
    out<<"{\"disk_write_errors\":"<<errors<<",\"omitted\":"<<(seq-recent.size())<<",\"events\":[";
    bool first=true;
    for(const auto& row:recent){if(!first)out<<',';first=false;out<<row;}
    out<<"]}";
  }
};
inline DefenseTrace& defenseTrace(){static DefenseTrace t;return t;}
