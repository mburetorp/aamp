#!/bin/bash
# Apply native macOS bundle metadata to an existing AAMP.app.
set -Eeuo pipefail
[[ $# == 1 ]] || { echo "Usage: $0 /path/to/AAMP.app" >&2; exit 2; }
APP="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
ICON="$REPO/source/data/app/icon.ico"
STAGE=$(mktemp -d "${TMPDIR:-/tmp}/aamp-icon.XXXXXX")
trap 'rm -rf "$STAGE"' EXIT
[[ -f "$ICON" && -f "$APP/Contents/Info.plist" ]]
# Decode original ICO via its embedded PNG or a standalone BMP.
python3 - "$ICON" "$STAGE" <<'PYICO'
import struct,sys,pathlib
p=pathlib.Path(sys.argv[1]).read_bytes(); out=pathlib.Path(sys.argv[2]); r,t,n=struct.unpack_from('<HHH',p); assert (r,t)==(0,1) and n
entries=[]
for i in range(n):
 w,h,c,z,planes,bpp,size,off=struct.unpack_from('<BBBBHHII',p,6+16*i)
 assert off+size<=len(p)
 entries.append((w or 256,h or 256,bpp,p[off:off+size]))
for w,h,bpp,d in sorted(entries,key=lambda x:(x[0]*x[1],x[2]),reverse=True):
 print('ICO entry',w,h,bpp,len(d))
 if d.startswith(b'\x89PNG\r\n\x1a\n'):
  (out/'original.png').write_bytes(d); break
 if len(d)<40: continue
 hs,dw,dh,planes,bits,compression=struct.unpack_from('<IiiHHI',d)
 if hs<40 or bits not in (24,32) or compression!=0 or dw!=w or abs(dh)!=2*h: continue
 stride=((w*bits+31)//32)*4; maskstride=((w+31)//32)*4
 if hs+stride*h>len(d): continue
 import zlib
 rows=[]; hasalpha=bits==32 and any(d[hs+y*stride+x*4+3] for y in range(h) for x in range(w))
 for y in range(h):
  sy=h-1-y if dh>0 else y; row=bytearray([0])
  for x in range(w):
   off=hs+sy*stride+x*(bits//8); b,g,r=d[off:off+3]; mo=hs+stride*h+sy*maskstride+x//8
   mask=mo<len(d) and d[mo]&(128>>(x%8)); alpha=d[off+3] if hasalpha else (0 if mask else 255)
   row.extend((r,g,b,alpha))
  rows.append(row)
 def chunk(t,v): return struct.pack('>I',len(v))+t+v+struct.pack('>I',zlib.crc32(t+v)&0xffffffff)
 (out/'original.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(rows)))+chunk(b'IEND',b'')); break
else: raise SystemExit('No supported ICO representation')
PYICO
mkdir "$STAGE/AAMP.iconset"
for n in 16 32 128 256 512; do
  sips -z "$n" "$n" "$STAGE/original.png" --out "$STAGE/AAMP.iconset/icon_${n}x${n}.png"
  sips -z "$((n*2))" "$((n*2))" "$STAGE/original.png" --out "$STAGE/AAMP.iconset/icon_${n}x${n}@2x.png"
done
iconutil -c icns "$STAGE/AAMP.iconset" -o "$APP/Contents/Resources/AAMP.icns"
python3 - "$APP/Contents/Info.plist" <<'PY'
import plistlib,sys
p=sys.argv[1]
with open(p,'rb') as f: d=plistlib.load(f)
d.update(CFBundleShortVersionString='3.0.0',CFBundleVersion='3.0.0',CFBundleIconFile='AAMP.icns')
with open(p,'wb') as f: plistlib.dump(d,f)
PY
plutil -lint "$APP/Contents/Info.plist"
codesign --force --sign - "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"
lipo "$APP/Contents/MacOS/aamp-bin" -verify_arch x86_64 arm64
