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
#include "flight_planner.h"
#include "storm_peaks.h"
#include <iostream>
#include <iomanip>
#include <filesystem>
#include <stdexcept>
#include <limits>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace fs=std::filesystem;
using P=Position;
using Loop=std::vector<P>;
using namespace std;
struct Site { P p; bool ore; };
vector<Site> sites;
float radius=110;
// Patrol only. Navigator still handles the final approach to a live node.
constexpr float patrolClearance=14.5f;
float len(P a,P b){return hypot(a.x-b.x,a.y-b.y);}
P mixp(P a,P b,float t){return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};}
float cross(P a,P b,P c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);}
float dist(P a,P b,P p,bool xyz){
 float x=b.x-a.x,y=b.y-a.y,z=xyz?b.z-a.z:0;
 float u=clamp(((p.x-a.x)*x+(p.y-a.y)*y+(p.z-a.z)*z)/max(.0001f,x*x+y*y+z*z),0.f,1.f);
 P q=mixp(a,b,u);
 float dx=p.x-q.x,dy=p.y-q.y,dz=xyz?p.z-q.z:0;
 return dx*dx+dy*dy+dz*dz;
}
float nearest(const Loop& l,P p,bool xyz=false){
 float d=1e30f;P a=l.back();
 for(auto b:l){d=min(d,dist(a,b,p,xyz));a=b;}
 return sqrt(d);
}
float lengthOf(const Loop& l){float d=0;P a=l.back();for(auto b:l){d+=len(a,b);a=b;}return d;}
bool simple(Loop& l,bool repair){
 int n=l.size();
 for(int pass=0;pass<2*n;pass++){
  bool hit=false;
  for(int i=0;i<n&&!hit;++i)for(int j=i+2;j<n;++j){
   if(i==0&&j==n-1)continue;
   P a=l[i],b=l[(i+1)%n],c=l[j],d=l[(j+1)%n];
   if(cross(a,b,c)*cross(a,b,d)<0&&cross(c,d,a)*cross(c,d,b)<0){
    if(!repair)return false;
    reverse(l.begin()+i+1,l.begin()+j+1);hit=true;break;
   }
  }
  if(!hit)return true;
 }
 return false;
}
Loop hull(){
 Loop p,h;for(auto s:sites)p.push_back(s.p);
 sort(p.begin(),p.end(),[](P a,P b){return a.x==b.x?a.y<b.y:a.x<b.x;});
 for(int pass=0;pass<2;++pass){
  size_t start=h.size();
  for(P q:p){
   while(h.size()>=start+2&&cross(h[h.size()-2],h.back(),q)<=0)h.pop_back();
   h.push_back(q);
  }
  h.pop_back();reverse(p.begin(),p.end());
 }
 return h;
}
Loop dense(const Loop& l,float step){
 Loop out;P a=l.back();
 for(P b:l){
  int n=max(1,int(ceil(len(a,b)/step)));
  for(int j=1;j<=n;++j)out.push_back(mixp(a,b,float(j)/n));
  a=b;
 }
 return out;
}
float turn(P a,P b,P c){
 return clamp(((b.x-a.x)*(c.x-b.x)+(b.y-a.y)*(c.y-b.y))/max(.001f,len(a,b)*len(b,c)),-1.f,1.f);
}
float score(const Loop& l,const Loop& anchors){
 float cost=lengthOf(l);int n=l.size();
 for(int i=0;i<n;++i){
  auto a=l[(i+n-1)%n],b=l[i],c=l[(i+1)%n];
  float k=1-turn(a,b,c);
  cost+=100*k*k+max(0.f,54-len(b,c))*3;
 }
 for(auto p:anchors)cost+=max(0.f,nearest(l,p)-145)*3;
 for(auto s:sites){
  float miss=max(0.f,nearest(l,s.p)-radius*.82f);
  cost+=min(460.f,miss*5);
 }
 return cost;
}
// Grow the outline toward missed clusters, accounting for the coverage
// lost by replacing an existing edge and the cost of the two new turns.
void grow(Loop& l){
 const float limit=lengthOf(l)*1.055f;
 for(int pass=0;pass<18;++pass){
  const int n=l.size();
  vector<float> siteDist;
  for(auto s:sites)siteDist.push_back(nearest(l,s.p));
  float best=0;int pick=-1;P chosen{};
  for(size_t k=0;k<sites.size();++k){
   if(siteDist[k]<radius*.9f||siteDist[k]>radius+360)continue;
   const P site=sites[k].p;
   for(int i=0;i<n;++i){
    P a=l[i],b=l[(i+1)%n];
    if(dist(a,b,site,false)>(siteDist[k]+60)*(siteDist[k]+60))continue;
    P m=mixp(a,b,.5f);
    P p=mixp(site,m,min(.8f,.65f*radius/max(1.f,len(m,site))));
    float extra=len(a,p)+len(p,b)-len(a,b);
    if(extra>420||lengthOf(l)+extra>limit||min(len(a,p),len(p,b))<45)continue;
    float bend=turn(a,p,b);
    if(bend<-.45f||turn(l[(i+n-1)%n],a,p)<-.35f||turn(p,b,l[(i+2)%n])<-.35f)continue;
    float gain=0;
    for(size_t j=0;j<sites.size();++j){
     P s=sites[j].p;
     float d=sqrt(min(dist(a,p,s,false),dist(p,b,s,false)));
     if(siteDist[j]>radius&&d<radius*.92f)gain+=1;
     if(siteDist[j]<=radius&&d>radius&&dist(a,b,s,false)<=radius*radius)gain-=1;
    }
    float value=65*gain-extra-18*(1-bend);
    if(value<=best)continue;
    Loop trial=l;trial.insert(trial.begin()+i+1,p);
    if(simple(trial,false)){best=value;pick=i+1;chosen=p;}
   }
  }
  if(pick<0)break;
  l.insert(l.begin()+pick,chosen);
 }
}
Loop optimize(Loop seed,bool extend=false){
 if(seed.size()<3||lengthOf(seed)>60000)throw runtime_error("Invalid zone outline.");
 Loop l;
 for(auto p:dense(seed,125))if(l.empty()||len(p,l.back())>88)l.push_back(p);
 if(l.size()>3&&len(l.front(),l.back())<45)l.pop_back();
 if(l.size()<3||l.size()>220||!simple(l,true))throw runtime_error("Use a smaller zone or a better spaced outline.");
 const auto anchors=l;float best=score(l,anchors);
 for(float step:{54.f,36.f,24.f,16.f,9.f,5.f}){
  for(int i=0;i<int(l.size());++i){
   P p=l[i],chosen=p;
   for(int k=0;k<8;k++){
    float a=k*.785398163f;
    l[i]={p.x+step*cos(a),p.y+step*sin(a),p.z};
    if(len(l[i],anchors[i])>145||!simple(l,false))continue;
    float v=score(l,anchors);
    if(v<best){best=v;chosen=l[i];}
   }
   l[i]=chosen;
  }
 }
 if(extend)grow(l);
 // Cut corners twice, including the seam. Never keep a crossing.
 for(int pass=0;pass<2;++pass){
  Loop q;P a=l.back();
  for(P b:l){q.push_back(mixp(a,b,.22f));q.push_back(mixp(a,b,.78f));a=b;}
  if(simple(q,false))l=std::move(q);
 }
 for(size_t i=0;i<l.size();i++){
  P a=l[(i+l.size()-1)%l.size()],b=l[i],c=l[(i+1)%l.size()];
  if(turn(a,b,c)<-.25f||len(b,c)<.5f)throw runtime_error("Tight reversal in candidate. Adjust your outline.");
  for(size_t j=i+1;j<l.size();++j){
   if(j==i+1||(i==0&&j+1==l.size()))continue;
   if(dist(b,c,l[j],false)<.01f||dist(l[j],l[(j+1)%l.size()],b,false)<.01f)
    throw runtime_error("Overlapping candidate edges.");
  }
 }
 return dense(l,32);
}
string coord(P p){return to_string(int(p.x))+", "+to_string(int(p.y));}
struct MapCheck {
 spatial::Terrain terrain;VmapCollision vm;spatial::World world;
 string problem;
 explicit MapCheck(fs::path data){
 string error;
 if(!vm.load(data/"vmaps",571,error))throw runtime_error(error);
 terrain.configure(data/"maps",571);world.bind(&terrain,&vm,571);
 }
 bool surface(P q){
  if(stormPeaksHill(571,q.x,q.y)){
   problem="Storm Peaks elite hill near "+coord(q);
   return false;
  }
  vm.prepare(q);
  if(terrain.status(q.x,q.y)!=spatial::TileStatus::Ready)terrain.wait(q.x,q.y,3000);
  auto g=terrain.sample(q.x,q.y);
  if(g.hasFlightSurface()&&vm.covered(q))return true;
  char names[120];
  int x=int(32-q.x*3./1600),y=int(32-q.y*3./1600);
  snprintf(names,sizeof(names),"571%02d%02d.map / 571_%02d_%02d.vmtile",x,y,y,x);
  problem=string(!g.known?"Terrain unavailable":!g.hasFlightSurface()?"Terrain hole":"VMap incomplete")+
     " near "+coord(q)+" ("+names+")";
  return false;
 }
 bool strip(P a,P b){
  float d=len(a,b);if(d<.5f)return false;
  int steps=int(ceil(d/1.5f));
  for(int i=0;i<=steps;++i)for(float side:{0.f,-2.f,2.f,-1.6f,1.6f}){
   P q=mixp(a,b,float(i)/steps);
   q.x-=side*(b.y-a.y)/d;q.y+=side*(b.x-a.x)/d;
   if(!surface(q))return false;
  }
  return true;
 }
 // Rotate the loop so gaps crossing the original seam get the same
 // two-sided search as any other leg. Never export an unchecked chord.
 int repair(Loop& l){
  for(int pass=0;pass<=24;++pass){
   int n=l.size(),i=0;
   for(;i<n&&strip(l[i],l[(i+1)%n]);++i){}
   if(i==n)return pass;
   string why=problem;
   rotate(l.begin(),l.begin()+(i+n-n/2)%n,l.end());
   int left=n/2,right=left+1;
   while(left>1&&!strip(l[left-1],l[left]))--left;
   while(right<n-2&&!strip(l[right],l[right+1]))++right;
   Loop best;float cost=1e9f;
   for(int pad:{1,3,6,12,24}){
    int lo=left-pad,hi=right+pad;
    if(lo<1||hi>=n-1)break;
    P a=l[lo],b=l[hi];float span=len(a,b);
    if(span<5||span>1250)continue;
    for(float shift:{0.f,12.f,-12.f,24.f,-24.f,48.f,-48.f,80.f,-80.f,130.f,-130.f,220.f,-220.f,360.f,-360.f,570.f,-570.f}){
     P mid=mixp(a,b,.5f);
     mid.x-=shift*(b.y-a.y)/span;mid.y+=shift*(b.x-a.x)/span;
     if(turn(a,mid,b)<.3f||turn(l[lo-1],a,mid)<.55f||turn(mid,b,l[hi+1])<.55f)continue;
     float value=len(a,mid)+len(mid,b)+40*(1-turn(a,mid,b));
     if(value>=cost||!strip(a,mid)||!strip(mid,b))continue;
     Loop arc{a,mid,b};
     spatial::roundFlightCorners(arc,[&](P u,P v){return strip(u,v);});
     Loop trial(l.begin(),l.begin()+lo);
     trial.insert(trial.end(),arc.begin(),arc.end());
     trial.insert(trial.end(),l.begin()+hi+1,l.end());
     if(simple(trial,false)){cost=value;best=std::move(trial);}
    }
    if(!best.empty())break;
   }
   if(best.empty()||pass==24)throw runtime_error(why+". No verified bypass.");
   cout<<"Bypassed "<<why<<"\n";
   l=dense(best,32);
  }
  return 0;
 }
 // Search a band on both sides of the outline. A low pass can be
 // preferable to a short line over a summit, especially above herb sites.
 Loop contour(const Loop& l){
  Loop knots;
  for(auto p:l)if(knots.empty()||len(knots.back(),p)>65)knots.push_back(p);
  if(knots.size()<6)return l;
  if(len(knots.front(),knots.back())<40)knots.pop_back();
  const int n=knots.size(),lanes=11;
  struct Lane {P p;float cost=1e20f,local=0;int prev=-1;};
  vector<array<Lane,lanes>> table(n+1);
  for(int i=0;i<=n;i++){
   auto a=knots[(i+n-1)%n],b=knots[i%n],c=knots[(i+1)%n];
   float span=max(.1f,len(a,c));
   for(int k=0;k<lanes;k++){
    if((i==0||i==n)&&k!=5)continue;
    auto& lane=table[i][k];float side=24.f*(k-5);
    P p{b.x-side*(c.y-a.y)/span,b.y+side*(c.x-a.x)/span,0};
    if(terrain.status(p.x,p.y)!=spatial::TileStatus::Ready)terrain.wait(p.x,p.y);
    auto ground=terrain.sample(p.x,p.y);
    if(!ground.hasFlightSurface())continue;
    p.z=ground.flightSurface()+patrolClearance;lane.p=p;
    lane.local=.13f*abs(side);
    for(auto s:sites){
     if(len(b,s.p)>radius+45)continue;
     float d=spatial::flightPlanDist(p,s.p);
     lane.local+=clamp((d-radius*.78f)*.12f,-6.f,19.f);
    }
    if(!i){lane.cost=0;continue;}
    for(int j=max(0,k-3);j<=min(lanes-1,k+3);++j){
     auto& prev=table[i-1][j];if(prev.cost>1e18f)continue;
     P u=prev.p;float distance=len(u,p);if(distance<25||distance>165)continue;
     float peak=max(u.z,p.z);
     for(int q=1;q<10;++q){
      P v=mixp(u,p,q*.1f);
      if(terrain.status(v.x,v.y)!=spatial::TileStatus::Ready)terrain.wait(v.x,v.y);
      auto g=terrain.sample(v.x,v.y);
      if(!g.hasFlightSurface()){peak=1e20f;break;}
      peak=max(peak,g.flightSurface()+patrolClearance);
     }
     float value=prev.cost+distance+lane.local+1.3f*abs(u.z-p.z)+
          2.f*(peak-max(u.z,p.z))+.38f*(peak-b.z)+2.f*(k-j)*(k-j);
     if(i>1)value+=52.f*(1-turn(table[i-2][prev.prev].p,u,p));
     if(value<lane.cost){lane.cost=value;lane.prev=j;}
    }
   }
  }
  if(table[n][5].prev<0)throw runtime_error("No connected contour corridor.");
  Loop result(n);int k=5;
  for(int i=n;i>0;--i){k=table[i][k].prev;result[i-1]=table[i-1][k].p;}
  for(int pass=0;pass<2;pass++){
   Loop q;P a=result.back();
   for(P b:result){q.push_back(mixp(a,b,.23f));q.push_back(mixp(a,b,.77f));a=b;}
   result.swap(q);
  }
  if(!simple(result,true))throw runtime_error("Contour loop crosses itself.");
  return dense(result,32);
 }
 void soften(Loop& l){
  float total=lengthOf(l);
  int count=max(8,int(ceil(total/21.f)));
  Loop even;
  P a=l.back();float along=0;
  for(P b:l){
   float d=len(a,b);
   while(d>.01f&&even.size()<size_t(count)&&even.size()*total/count<along+d)
    even.push_back(mixp(a,b,(even.size()*total/count-along)/d));
   along+=d;a=b;
  }
  for(int pass=0;pass<20;++pass){
   auto old=even;
   for(size_t i=0;i<old.size();++i){
    P mid=mixp(old[(i+old.size()-1)%old.size()],old[(i+1)%old.size()],.5f);
    even[i]=mixp(old[i],mid,.5f);
   }
  }
  if(even.size()>=3&&simple(even,false))l.swap(even);
 }
 // Report the actual vertical gap above the local surface, weighted by
 // distance along the route rather than by the density of waypoints.
 vector<float> clearances(const Loop &l){
  vector<float> heights;
  P a=l.back();
  for(P b:l){
   int count=max(1,int(ceil(len(a,b)/2)));
   for(int i=0;i<count;++i){
    auto q=mixp(a,b,float(i)/count);
    if(!surface(q))throw runtime_error(problem);
    float gap=q.z-terrain.sample(q.x,q.y).flightSurface();
    if(!isfinite(gap)||gap<patrolClearance)
     throw runtime_error("Insufficient patrol clearance near "+coord(q));
    heights.push_back(gap);
   }
   a=b;
  }
  sort(heights.begin(),heights.end());
  return heights;
 }
 // Test the volume the character flies through, not the top of the
 // tallest object above it. Exact world checks follow lane selection.
 bool lowEdge(P a,P b){
  float d=len(a,b);
  if(d<3 || d>38 || stormPeaksHill(571,a.x,a.y))return false;
  vm.prepare(a);
  if(!vm.covered(a)||!vm.covered(b))return false;
  for(float side:{0.f,-4.f,4.f,-2.f,2.f}){
   P u=a,v=b;
   u.x-=side*(b.y-a.y)/d;u.y+=side*(b.x-a.x)/d;
   v.x+=u.x-a.x;v.y+=u.y-a.y;
   for(float up:{0.f,-4.f,4.f}){
    u.z=a.z+up;v.z=b.z+up;
    if(vm.raycast(u,v).hit)return false;
   }
  }
  return true;
 }
 // Pick a connected sequence of lateral offsets. Include the closing
 // edge in the search so a trunk at the XML seam is not a special case.
 void skirtObstacles(Loop& l){
  int n=int(l.size());
  auto project=[&](P& p){
   if(!surface(p))return false;
   p.z=terrain.sample(p.x,p.y).flightSurface()+patrolClearance+.1f;
   return true;
  };
  for(auto& p:l)if(!project(p))throw runtime_error(problem);
  for(int i=0;i<n;i++){
   if(turn(l[(i+n-1)%n],l[i],l[(i+1)%n])>.98f &&
      lowEdge(l[(i+n-1)%n],l[i])&&lowEdge(l[i],l[(i+1)%n])){
    rotate(l.begin(),l.begin()+i,l.end());
    break;
   }
  }
  constexpr int middle=10,width=2*middle+1;
  struct Lane {P p{};float cost=1e30f;int prev=-1;};
  vector<array<Lane,width>> rows(n+1);
  rows[0][middle]={l.front(),0,-1};
  for(int i=1;i<=n;++i){
   P a=l[(i+n-1)%n],b=l[i%n],c=l[(i+1)%n];
   float span=max(.1f,len(a,c));
   for(int k=0;k<width;++k){
    if((i==1||i>=n-1)&&k!=middle)continue;
    float shift=(k-middle)*5.f;
    P q{b.x-shift*(c.y-a.y)/span,b.y+shift*(c.x-a.x)/span,b.z};
    if(!project(q))continue;
    auto& lane=rows[i][k];
    for(int j=max(0,k-3);j<=min(width-1,k+3);++j){
     const auto& prev=rows[i-1][j];
     if(prev.cost>=1e29f)continue;
     float d=len(prev.p,q);
     if(d<4 || d>38)continue;
     float rise=abs(prev.p.z-q.z);
     float cost=prev.cost+d+.16f*abs(shift)+.75f*rise+2*(j-k)*(j-k);
     // Avoid shortcuts across a ravine or cliff. A clear ray over a deep
     // dip would still leave the character far above nearby resources.
     cost+=5.f*max(0.f,rise-.55f*d);
     for(float t:{.25f,.5f,.75f}){
      P probe=mixp(prev.p,q,t);
      auto g=terrain.sample(probe.x,probe.y);
      if(!g.hasFlightSurface()){cost+=10000.f;break;}
      cost+=1.5f*max(0.f,abs(probe.z-g.flightSurface()-patrolClearance)-2.f);
     }
     if(i>1){
      float bend=turn(rows[i-2][prev.prev].p,prev.p,q);
      if(bend<.51f)continue;
      cost+=125*(1-bend);
     }
     if(cost>=lane.cost)continue;
     if(!lowEdge(prev.p,q))cost+=10000.f;
     if(cost<lane.cost)lane={q,cost,j};
    }
   }
  }
  if(rows[n][middle].prev<0)throw runtime_error("No connected low lanes.");
  Loop path(n);
  int k=middle;
  for(int i=n;i>0;--i){
   k=rows[i][k].prev;
   path[i-1]=rows[i-1][k].p;
  }
  if(!simple(path,false))throw runtime_error("Low lanes cross.");
  // The offset search can leave kinks where the route changes lanes.
  // Relax turns cyclically, including the closing edge. Recheck both
  // incident chords before accepting a move and limit total lateral drift.
  const Loop original=path;
  for(int pass=0;pass<6;++pass){
   for(int step=0;step<n;++step){
    int i=pass%2?n-1-step:step;
    P a=path[(i+n-1)%n],b=path[i],c=path[(i+1)%n];
    if(turn(a,b,c)>.995f)continue;
    P middle=mixp(a,c,len(a,b)/(len(a,b)+len(b,c)));
    for(float strength:{.55f,.25f,.1f}){
     P q=mixp(b,middle,strength);
     if(len(q,original[i])>5.f || !project(q))continue;
     if(!lowEdge(a,q)||!lowEdge(q,c))continue;
     path[i]=q;
     break;
    }
   }
  }
  if(!simple(path,false))path=original;
  l.swap(path);
 }
 // A periodic cubic B-spline shares position, tangent and curvature at
 // every span boundary, including the one between the last and first spans.
 // The original lanes guide the curve; they are not steering targets.
 Loop curveLoop(const Loop& knots,bool wide){
  const int n=int(knots.size());
  Loop fine;
  for(int i=0;i<n;++i){
   auto a=knots[(i+n-1)%n],b=knots[i],c=knots[(i+1)%n],d=knots[(i+2)%n];
   int steps=max(8,int(ceil(max({len(a,b),len(b,c),len(c,d)})/1.5f)));
   for(int j=0;j<steps;++j){
    double t=double(j)/steps,u=1-t;
    double wa=u*u*u/6,wb=(4-6*t*t+3*t*t*t)/6;
    double wc=(4-6*u*u+3*u*u*u)/6,wd=t*t*t/6;
    fine.push_back({float(wa*a.x+wb*b.x+wc*c.x+wd*d.x),
                    float(wa*a.y+wb*b.y+wc*c.y+wd*d.y),0});
   }
  }
  // Space the XML samples by distance along the curve. Divide the entire
  // perimeter evenly so the closing segment is the same length as the rest.
  // Widen bends in distance space, so closely packed knots do not
  // concentrate a full turn into a few yards. Refit and recheck once.
  const double total=lengthOf(fine);
  const int count=max(8,int(ceil(total/(wide?20.0:5.0))));
  Loop curve;
  double along=0;
  for(size_t i=0;i<fine.size();++i){
   P a=fine[i],b=fine[(i+1)%fine.size()];
   double span=len(a,b);
   while(span>0 && curve.size()<size_t(count) && curve.size()*total/count<along+span){
    P q=mixp(a,b,float((curve.size()*total/count-along)/span));
    // Validate the coordinates that the six-significant-digit XML will use.
    q.x=stof(formatGathererFloat(q.x));
    q.y=stof(formatGathererFloat(q.y));
    curve.push_back(q);
   }
   along+=span;
  }
  if(curve.size()!=size_t(count)||!simple(curve,false))
   throw runtime_error("Invalid closed flight curve.");
  if(wide)return curveLoop(curve,false);
  for(size_t i=0;i<curve.size();++i)
   if(!strip(curve[i],curve[(i+1)%curve.size()]))
    throw runtime_error("Unchecked curve near "+coord(curve[i]));
  return curve;
 }
 void validate(Loop &l,float grade){
 soften(l);
 repair(l);
 int n=l.size();
 // Ease only the tight corners left by local bypasses. Keep each edit
 // inside verified coverage and keep the original if it creates a crossing.
 Loop eased=l;
 for(int pass=0;pass<6;++pass)for(int i=0;i<n;++i){
  auto a=eased[(i+n-1)%n],b=eased[i],c=eased[(i+1)%n];
  if(turn(a,b,c)>.965f)continue;
  P q=mixp(b,mixp(a,c,.5f),.5f);
  if(len(q,a)>4&&len(q,c)>4&&strip(a,q)&&strip(q,c))eased[i]=q;
 }
 if(simple(eased,false))l.swap(eased);
 skirtObstacles(l);
 Loop lanes=l;
 try{validateCurve(l,grade,true);}
 catch(const runtime_error&){l=lanes;validateCurve(l,grade,false);}
 }
 void validateCurve(Loop& l,float grade,bool wide){
 l=curveLoop(l,wide);
 int n=int(l.size());
 struct Sample {float t,low;};
 vector<vector<Sample>> samples(n);
 vector<float> floor(n,-1e8f);
 for(int i=0;i<n;i++){
  int j=(i+1)%n;P a=l[i],b=l[j];
  int steps=max(1,int(ceil(len(a,b)/2)));
  for(int k=0;k<=steps;k++){
   P p=mixp(a,b,float(k)/steps);
   for(float side:{0.f,-2.f,2.f}){
    P q=p;q.x-=side*(b.y-a.y)/len(a,b);q.y+=side*(b.x-a.x)/len(a,b);
    if(!surface(q))throw runtime_error(problem);
    float low=terrain.sample(q.x,q.y).flightSurface()+patrolClearance+.1f;
    samples[i].push_back({float(k)/steps,low});
    if(k==0)floor[i]=max(floor[i],low);
    if(k==steps)floor[j]=max(floor[j],low);
   }
  }
 }
 // Lift only the deficient segments. On a slope the two endpoints do
 // not both need the elevation of the highest point on the segment.
 auto base=floor;
 for(int i=0;i<n;++i){
  int j=(i+1)%n;
  for(auto s:samples[i]){
   float lift=s.low-(base[i]+(base[j]-base[i])*s.t);
   floor[i]=max(floor[i],base[i]+lift);
   floor[j]=max(floor[j],base[j]+lift);
  }
 }
 for(int retry=0;retry<10;retry++){
  for(int i=0;i<n;i++)l[i].z=floor[i];
  // Propagate a grade limit in both directions and across the closing leg.
  for(int pass=0;pass<2;pass++)for(int k=0;k<2*n;k++){
   int i=pass?(2*n-k)%n:k%n,j=(i+(pass?n-1:1))%n;
   l[j].z=max(l[j].z,l[i].z-grade*len(l[i],l[j]));
  }
  // Fill short dips without lowering any clearance floor. Cap the lift
  // so nearby resources remain within the requested 3D range.
  auto smooth=l;
  for(int pass=0;pass<5;++pass){
   Loop old=smooth;
   for(int i=0;i<n;++i){
    int a=(i+n-1)%n,b=(i+1)%n;
    float t=len(l[a],l[i])/(len(l[a],l[i])+len(l[i],l[b]));
    float z=mixp(old[a],old[b],t).z;
    smooth[i].z=max(old[i].z,min(l[i].z+1.5f,z));
   }
  }
  if(flightVerticalTravel(smooth,true)<=flightVerticalTravel(l,true))l.swap(smooth);
  bool ok=true;
  for(int i=0;i<n;i++){
   int j=(i+1)%n;P a=l[i],b=l[j];vm.prepare(a);
   if(!spatial::flightWorldClear(world,a,b)){
    ok=false;floor[i]=max(floor[i],a.z+3);floor[j]=max(floor[j],b.z+3);
   }
   for(float side:{0.f,-2.f,2.f})for(float up:{-2.f,0.f,2.f}){
    P u=a,v=b;float dx=-side*(b.y-a.y)/len(a,b),dy=side*(b.x-a.x)/len(a,b);
    u.x+=dx;v.x+=dx;u.y+=dy;v.y+=dy;u.z+=up;v.z+=up;
    world.ensure(u,3000);world.ensure(v,3000);
    auto hit=world.raycast(u,v);
    if(hit.state==spatial::QueryState::Unknown)throw runtime_error("Missing collision tile near "+coord(u));
    if(hit.state==spatial::QueryState::Hit){ok=false;floor[i]=max(floor[i],a.z+3);floor[j]=max(floor[j],b.z+3);}
   }
  }
  if(ok){
   for(int i=0;i<n;++i)
    if(turn(l[(i+n-1)%n],l[i],l[(i+1)%n])<.5f)
      throw runtime_error("Sharp turn near "+coord(l[i]));
   return;
  }
 }
 throw runtime_error("Blocked corridor after ten height passes.");
 }
};
Loop ring(){
 P c{};for(auto s:sites){c.x+=s.p.x/sites.size();c.y+=s.p.y/sites.size();}
 vector<Loop> bins(24);Loop l;
 for(auto s:sites){
  int i=clamp(int((atan2(s.p.y-c.y,s.p.x-c.x)+3.141593f)*24/6.283186f),0,23);
  bins[i].push_back(s.p);
 }
 for(auto b:bins)if(!b.empty()){
  sort(b.begin(),b.end(),[&](P a,P d){return len(a,c)<len(d,c);});
  l.push_back(b[b.size()*2/3]);
 }
 return l;
}
int countNear(const Loop& l,bool xyz){int n=0;for(auto s:sites)n+=nearest(l,s.p,xyz)<=radius;return n;}
void preview(fs::path file,const Loop& l,bool checked){
 float x=1e6,y=1e6,X=-1e6,Y=-1e6;
 auto bounds=[&](P p){x=min(x,-p.y);X=max(X,-p.y);y=min(y,-p.x);Y=max(Y,-p.x);};
 for(auto s:sites)bounds(s.p);
 for(auto p:l)bounds(p);
 float k=max(X-x,Y-y)/850;
 ofstream o(file);
 o<<"<svg xmlns='http://www.w3.org/2000/svg' viewBox='"<<x-45*k<<" "<<y-106*k<<" "<<X-x+90*k<<" "<<Y-y+169*k<<"' style='background:#101e2c'>"
   <<"<rect x='-50000' y='-50000' width='100000' height='100000' fill='#101e2c'/><g font-family='Segoe UI,Arial,sans-serif' fill='white' font-size='"<<18*k<<"'><text x='"<<x<<"' y='"<<y-71*k<<"' font-weight='bold'>ROUTE FORGE   /   "<<countNear(l,checked)<<" of "<<sites.size()<<" sites within "<<radius<<" yd   /   "<<int(lengthOf(l))<<" yd horizontal</text>"
   <<"<text x='"<<x<<"' y='"<<y-41*k<<"' fill='#9cbdce'>"<<(checked?"3D distance · map checks passed":"2D preview only · terrain unchecked")<<"</text>"
   <<"<text x='"<<x<<"' y='"<<Y+43*k<<"'><tspan fill='#5ee6aa'>Herbs</tspan>     <tspan fill='#ffc070'>Ore</tspan>     Dim points outside range</text></g>";
 for(int i=0;i<2;i++){
  o<<"<polygon fill='none' stroke='"<<(i?"#67d9ff":"#213c50")<<"' stroke-width='"<<(i?2.6f*k:2*radius)<<"' stroke-linejoin='round' points='";
  for(auto a:l)o<<-a.y<<","<<-a.x<<" ";
  o<<"'/>";
 }
 for(auto s:sites)o<<"<circle cx='"<<-s.p.y<<"' cy='"<<-s.p.x<<"' r='"<<4*k<<"' fill='"<<(s.ore?"#ffc070":"#5ee6aa")<<"' stroke='#101e2c' stroke-width='"<<k<<"' opacity='"<<(nearest(l,s.p,checked)<=radius?1:.32)<<"'/>";
 o<<"</svg>";o.close();if(!o)throw runtime_error("Cannot write preview.");
}
int choose(string msg,int lo,int hi,int def){
 cout<<msg<<" ["<<def<<"] > "<<flush;string a;
 if(!getline(cin,a))throw runtime_error("Cancelled.");
 int v=a.empty()?def:stoi(a);if(v<lo||v>hi)throw runtime_error("Selection outside allowed range.");return v;
}
int run(){
 fs::path dir="RouteForge",data="data";
 vector<fs::path> zones;
 for(auto& e:fs::directory_iterator(dir/"zones"))if(e.path().extension()==".csv")zones.push_back(e.path());
 sort(zones.begin(),zones.end());
 cout<<"\n    ROUTE FORGE    /    Northrend    /    2.1\n\n";
 int def=1;for(int i=0;i<int(zones.size());++i){
  cout<<"    "<<i+1<<"   "<<zones[i].stem().string()<<"\n";
  if(zones[i].stem()=="Sholazar Basin")def=i+1;
 }
 auto csv=zones.at(choose("\nZone",1,zones.size(),def)-1);
 int kind=choose("1 Herbs    2 Mining    3 Both",1,3,3);
 radius=choose("Search radius in yards, 50-170",50,170,110);
 ifstream f(csv);string line;getline(f,line);
 while(getline(f,line)){
  if(line.empty())continue;
  replace(line.begin(),line.end(),',',' ');istringstream row(line);int map;string name;P p;
  if(!(row>>map>>name>>p.x>>p.y>>p.z)||map!=571||(name!="ore"&&name!="herb")||!(abs(p.x)<20000&&abs(p.y)<20000&&abs(p.z)<5000))throw runtime_error("Invalid zone CSV row.");
  if(stormPeaksExcludedNode(map,p.x,p.y,p.z))continue;
  bool ore=name=="ore";if(kind==3||(kind==2)==ore)sites.push_back({p,ore});
 }
 if(sites.size()<3||sites.size()>2500)throw runtime_error("Expected 3 to 2500 sites.");
 cout<<"Planning around "<<sites.size()<<" candidate locations...\n"<<flush;
 auto seed=csv;seed.replace_extension(".xml");Loop outline;
 if(fs::exists(seed)){
  auto p=loadGathererProfileFile(seed.string());
  if(!p.valid||!p.flying||p.notLoop)throw runtime_error("Invalid seed XML.");
  for(auto w:p.waypoints)outline.push_back(w.position);
 }else outline=ring();
 Loop l;
 try{l=optimize(outline);}catch(const runtime_error&){l=optimize(hull());}
 fs::create_directories(dir/"output");
 string base=csv.stem().string()+"-"+(kind==1?"Herbs":kind==2?"Mining":"Both")+"-"+to_string(int(radius));
 fs::path path;int i=0;
 do{path=dir/"output"/(base+"-"+to_string(++i));}while(fs::exists(path));
 fs::create_directory(path);cout<<"Output: "<<path.string()<<"\n";
 preview(path/"Preview.svg",l,false);
 cout<<"2D coverage "<<countNear(l,false)<<" / "<<sites.size()<<". Checking local terrain and VMaps...\n"<<flush;
 MapCheck checks(data);
 float best=-1e9f;
 string failure;
 ofstream report(path/"Route.txt");
 const Loop standard=l;
 Loop expanded;
 for(int variant=0;variant<4;++variant){
  try{
   if(variant==1)expanded=optimize(outline,true);
   if(variant==3&&expanded.empty())continue;
   auto test=variant%2?expanded:standard;
   if(variant>=2)test=checks.contour(test);
   checks.validate(test,variant>=2?.72f:.58f);
   auto heights=checks.clearances(test);
   int covered=countNear(test,true);
   float distance=0,turnCost=0,sharpest=0;
   for(size_t i=0;i<test.size();++i){
    P a=test[(i+test.size()-1)%test.size()],b=test[i],c=test[(i+1)%test.size()];
    distance+=spatial::flightPlanDist(b,c);
    turnCost+=1-turn(a,b,c);
    sharpest=max(sharpest,acos(turn(a,b,c))*57.29578f);
   }
   float vertical=flightVerticalTravel(test,true);
   float high=0;
   for(float gap:heights)high+=max(0.f,gap-18.f);
   float value=covered*85.f-distance-.95f*vertical-75.f*turnCost-16.f*flightVerticalReversals(test,true)
               -100.f*high/heights.size()-6.f*max(0.f,heights.back()-30.f)
               -100.f*max(0.f,sharpest-6.f);
   ostringstream line;
   line<<(variant>=2?"Contour ":"")<<(variant%2?"Cluster":"Standard")<<" loop: "<<covered<<"/"<<sites.size()
       <<" within "<<radius<<" yd in 3D, "<<int(distance)<<" yd flown, "
       <<int(vertical)<<" yd vertical travel, "<<flightVerticalReversals(test,true)<<" pitch reversals, "
       <<int(round(sharpest))<<" deg largest heading change, "
       <<int(heights.front())<<" / "<<int(round(heights[heights.size()/2]))<<" / "
       <<int(ceil(heights.back()))<<" yd clearance (minimum / median / peak)";
   cout<<line.str()<<"\n"<<flush;report<<line.str()<<"\n";
   if(value>best){best=value;l=std::move(test);}
  }catch(const runtime_error& e){
   failure=e.what();cout<<"Candidate rejected: "<<failure<<"\n";report<<failure<<"\n";
  }
 }
 if(best==-1e9f)throw runtime_error(failure);
 report<<"Selected loop: "<<countNear(l,true)<<" sites, "<<l.size()<<" points\n";
 GathererProfile g;g.valid=g.flying=true;for(P p:l)g.waypoints.push_back({p,GathererWaypointType::Flying});
 auto xml=writeGathererProfileXml(g);
 xml.insert(xml.find("<GathererProfile>"),"<!-- RouteForge 2: checked flight heights -->\n");
 auto read=parseGathererProfileXml(xml);PatrolLoop loop;
 if(!read.valid||read.notLoop||!read.flying||read.waypoints.size()!=l.size()||!applyGathererProfile(read,loop)||!loop.closed())throw runtime_error("Profile round trip failed.");
 preview(path/"Preview.svg",l,true);
 ofstream out(path/"route.tmp");out<<xml;out.close();if(!out)throw runtime_error("Cannot save route.");
 fs::rename(path/"route.tmp",path/(base+".xml"));
 cout<<"Saved "<<l.size()<<" waypoints. 3D proximity "<<countNear(l,true)<<" / "<<sites.size()<<".\n";
 return 0;
}
int main(){
 cout<<"ICC Navigator and RouteForge created by HighCard9\nCopyright (c) 2026 HighCard9  |  https://github.com/HighCard9/icc-navigator\n"<<flush;
 int code=0;
 try{
#ifdef _WIN32
 wchar_t exe[32768];auto n=GetModuleFileNameW(nullptr,exe,32768);
 if(n&&n<32768)fs::current_path(fs::path(exe).parent_path());
#endif
 code=run();
 }catch(const exception& e){cerr<<"No XML exported. "<<e.what()<<"\n";code=1;}
#ifdef _WIN32
 cout<<"Press Enter to close.";string ignored;getline(cin,ignored);
#endif
 return code;
}

