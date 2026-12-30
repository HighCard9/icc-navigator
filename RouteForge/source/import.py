# SPDX-License-Identifier: CPAL-1.0
# The contents of this file are subject to the Common Public Attribution License Version 1.0
# (the "License"); you may not use this file except in compliance with the License. You may
# obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
# The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
# been added to cover use of software over a computer network and provide for limited
# attribution for the Original Developer. In addition, Exhibit A has been modified to be
# consistent with Exhibit B.
# Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
# ANY KIND, either express or implied. See the License for the specific language governing
# rights and limitations under the License.
# The Original Code is ICC Navigator and RouteForge, including their original build scripts and
# tests.
# The Initial Developer and Original Developer is HighCard9.
# All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
import math,csv,collections,pathlib,hashlib
zones={3711:'Sholazar Basin',65:'Dragonblight',66:"ZulDrak",67:'Storm Peaks',210:'Icecrown',495:'Howling Fjord',3537:'Borean Tundra',394:'Grizzly Hills',4197:'Wintergrasp'}
kinds={n:'ore' for n in (189978,189979,189980,189981)}
kinds.update({n:'herb' for n in (189973,190169,190170,190171,190172,190173,190175,190176,191019,191303)})
out=pathlib.Path('bin/RouteForge/zones')
out.mkdir(parents=True,exist_ok=True)
rows=collections.defaultdict(list)
for line in open('db.sql', encoding='utf-8'):
 if not line.startswith('('):continue
 a=line.split(',')
 if len(a)<10 or a[2]!='571' or int(a[3]) not in zones or int(a[1]) not in kinds:continue
 rows[int(a[3])].append((kinds[int(a[1])],tuple(map(float,a[7:10]))))
print('SQL SHA256',hashlib.sha256(open('db.sql','rb').read()).hexdigest())
for z,name in zones.items():
 sites=[]
 def add(k,p):
  if any(math.dist(p,q)<5 and k==t for t,q in sites):return False
  sites.append((k,p));return True
 for k,p in rows[z]:add(k,p)
 n=len(sites)
 if z==3711 and pathlib.Path('observed.csv').is_file():
  for a in list(csv.reader(open('observed.csv')))[1:]:add(a[1],tuple(map(float,a[2:])))
 print(name,len(rows[z]),n,len(sites),collections.Counter(k for k,p in sites))
 with open(out/(name+'.csv'),'w') as f:
  print('map,kind,x,y,z',file=f)
  for k,p in sites:print(571,k,*p,sep=',',file=f)
