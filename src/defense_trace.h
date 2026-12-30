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
