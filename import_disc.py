"""Import the original US Windows PC disc without mounting it or running setup."""
from __future__ import annotations
import argparse, contextlib, hashlib, json, struct, zipfile
from pathlib import Path


def check(good, reason):
    if not good:
        raise ValueError(reason)


def directory(reader):
    pvd = reader(16, 2048)
    check(pvd[:7] == b'\x01CD001\x01', 'Expected an ISO 9660 disc')
    volume = pvd[40:72].decode('ascii').strip()
    check(volume.lower()=='neverhood', 'Disc label does not match Neverhood')
    def entry(r):
        check(len(r) >= 34 and 0 < r[32] <= len(r)-33, "Bad directory record")
        name = r[33:33+r[32]].split(b';')[0].decode('ascii')
        return name.upper(),struct.unpack_from('<I',r,2)[0],struct.unpack_from('<I',r,10)[0],r[25]&2
    _, first, size, _ = entry(pvd[156:])
    files, pending = {}, [('', first, size)]
    seen=set()
    while pending:
        folder, loc, length = pending.pop(0)
        check(folder not in seen, "Repeated folder")
        seen.add(folder)
        check(0<length<=1024*1024,'Invalid directory length')
        data = reader(loc,length)
        j=0
        while j<len(data):
            if not data[j]:
                j=(j//2048+1)*2048
                continue
            name, offset, count, sub = entry(data[j:j+data[j]])
            j+=data[j]
            if name in ('\0','\x01'):
                continue
            path=folder+name
            if sub:
                if path in ('DATA','SETUP'):
                    pending.append((path+'/',offset,count))
            elif path in TARGETS:
                check(path not in files, 'Duplicate input '+path)
                files[path]=(offset,count)
    check(files.keys()==TARGETS.keys(),'Missing '+str(set(TARGETS)-set(files)))
    return volume,files


TARGETS = {'SETUP/NHC.EXE':'NHC.EXE', **{'DATA/'+key+'.BLB':key+'.BLB' for key in ['A','C','HD','I','M','S','T']}}


@contextlib.contextmanager
def disc(source):
    if zipfile.is_zipfile(source):
        with zipfile.ZipFile(source) as arc:
            images=[n for n in arc.infolist() if n.filename.lower().endswith(('.bin','.iso'))]
            check(len(images)==1,'Select one disc image')
            image=images[0]
            check(image.file_size<900*1024*1024,'Expected a single CD')
            for n in arc.infolist():
                if n.filename.lower().endswith('.cue') and n.file_size<8192:
                    check(b'MODE1/2352' in arc.read(n),'Unknown CUE layout')
            with arc.open(image) as f:
                yield f, image.file_size
    else:
        with source.open('rb') as f:
            yield f, source.stat().st_size


def extract(source,out):
    check(not out.exists(),'Choose a new output directory')
    check(not any((p/'.git').exists() for p in [out,*out.parents]),'Keep original files outside any checkout')
    with disc(source) as (g,filesize):
        signature=g.read(16)
        stride,skip=(2352,16) if signature==b'\x00'+b'\xff'*10+b'\x00\x00\x02\x00\x01' else (2048,0)
        check(filesize%stride==0,'Bad disc sector count')
        def sectors(lba,size):
            check(0<lba and 0<size<=850*1024*1024 and (lba+(size+2047)//2048)*stride<=filesize, 'Invalid disc extent')
            g.seek(lba*stride)
            n=(size+2047)//2048
            raw=g.read(n*stride)
            check(len(raw)==n*stride,'Truncated input')
            if skip:
                return b''.join(raw[i+skip:i+skip+2048] for i in range(0,len(raw),stride))[:size]
            return raw[:size]
        volume, files=directory(sectors)
        out.mkdir(parents=True)
        manifest={'label':volume,'sector_size':stride,'sectors':filesize//stride,'files':{}}
        prev=0
        for name,(lba,count) in sorted(files.items(),key=lambda e:e[1][0]):
            check(lba>=prev and count>0 and lba*stride+count<=filesize,'Invalid extent for '+name)
            prev=lba+(count+2047)//2048
            digest=hashlib.sha256()
            with (out/TARGETS[name]).open('xb')as dest:
                for n in range(0,count,2048*256):
                    data=sectors(lba+n//2048,min(2048*256,count-n))
                    digest.update(data)
                    dest.write(data)
            manifest['files'][TARGETS[name]]=dict(lba=lba,size=count,sha256=digest.hexdigest())
            print(TARGETS[name],count,digest.hexdigest(),flush=True)
        while g.read(1048576):
            pass
    return manifest


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args()
    m=extract(args.source.resolve(),args.output.resolve())
    (args.output/'disc.json').write_text(json.dumps(m,indent=2)+'\n',encoding='utf-8')
