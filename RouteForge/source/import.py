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
