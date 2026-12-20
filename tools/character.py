"""Create BeatBuddy prompts, split transparent sheets and preview a pack."""
import argparse,json,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]
a=argparse.ArgumentParser();a.add_argument('action',choices=['prepare','build','check']);a.add_argument('slug');a.add_argument('name');args=a.parse_args()
if not re.fullmatch('[a-z][a-z0-9-]{0,39}',args.slug):a.error('use a short lowercase slug')
work=root/'.build/art'/args.slug;work.mkdir(parents=True,exist_ok=True)
out=root/'Characters'/args.slug
poses=json.loads((root/'Artwork/Atlas/pack.json').read_text())['poses']
ids=[p['id'] for p in poses];assert len(ids)==28
names=[f'pose{i}.png' for i in range(28)]+['poseDab.png','poseEase.png','poseCenter.png']
shots=['neutral standing','step','running','back view','tuck jump','landing','relaxed','nod','heel out','cross step','glide','knee up','plant foot','long stride','dash','crouch for jump','takeoff','descending','lean','point up','hands up','fold arms','pivot','profile','twirl','star leap','low crouch','cheer','dab pointing screen right','bend both elbows leaning right','symmetric front stance fists at chest','relaxed alternate']
if args.action=='prepare':
 for i in range(2):
  text=f'Generate one square transparent PNG of {args.name}. Detailed arcade pixel art. Exactly 16 separate full-body drawings, 4 columns by 4 rows, equal square cells, 10% clear padding per cell. Consistent clothing, proportions, palette and head size; face left unless specified. No cropping, duplicated limbs, scenery, shadows, grid, labels or effects. Keep feet aligned. '+('Use the attached first sheet as the design reference. ' if i else '')+'Rows in reading order:\n'+'\n'.join(', '.join(shots[j:j+4]) for j in range(i*16,i*16+16,4))
  (work/f'{i+1}.txt').write_text(text,encoding='utf8');print(text,'\nSave original as',work/f'{i+1}.png')
 raise SystemExit
from PIL import Image,ImageDraw
from sheet_check import validate
if args.action=='build':
 if out.exists():raise SystemExit('Pack exists. Review and back up before replacing.')
 cells=[]
 for n in (1,2):
  img=Image.open(work/f'{n}.png').convert('RGBA');w,h=img.size
  validate(img,4,n,16 if n==1 else 15)
  for i in range(16 if n==1 else 15):
   x,y=i%4,i//4;cell=img.crop((x*w//4,y*h//4,(x+1)*w//4,(y+1)*h//4));mask=cell.getchannel('A').point(lambda v:v if v>45 else 0);cell.putalpha(mask);box=mask.getbbox()
   if not box or min(box[0],box[1],cell.width-box[2],cell.height-box[3])<2:raise ValueError(f'Sheet {n} row {y+1} column {x+1}: empty, opaque or clipped. Repair gutters first.')
   cells.append(cell.crop(box))
 scale=min(410/cells[0].height,460/max(c.height for c in cells),486/max(c.width for c in cells));out.mkdir(parents=True)
 for name,cell in zip(names,cells):
  cell=cell.resize(tuple(round(d*scale) for d in cell.size),Image.Resampling.LANCZOS);canvas=Image.new('RGBA',(512,512));canvas.alpha_composite(cell,((512-cell.width)//2,470-cell.height));canvas.save(out/name)
 (out/'pack.json').write_text(json.dumps(dict(version=1,poses=poses,skins=[dict(id=args.slug,name=args.name,frames=dict(zip(ids,names)))]),indent=2),encoding='utf8')
pack=json.loads((out/'pack.json').read_text(encoding='utf8'));skin=pack['skins'][0]
if pack['version']!=1 or pack['poses']!=poses or skin['frames']!=dict(zip(ids,names)) or skin['id']!=args.slug or skin['name']!=args.name:raise ValueError('Invalid pack')
for bg in ['white','black']:
 preview=Image.new('RGB',(960,480),bg)
 for i,name in enumerate(names):
  im=Image.open(out/name);box=im.getbbox()
  if im.mode!='RGBA' or im.size!=(512,512) or not box or min(*box[:2],512-box[2],512-box[3])<2:raise ValueError(name)
  im.thumbnail((120,120));preview.paste(im,(i%8*120,i//8*120),im)
 preview.save(work/f'{bg}.png')
print('PASS 31 frames',out,'Previews:',work)
