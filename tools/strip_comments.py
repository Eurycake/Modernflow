import re,sys
def strip(src):
    out=[];i=0;n=len(src);st=None
    while i<n:
        c=src[i]
        if c in '"\'':
            j=i+1
            while j<n and src[j]!=c:
                j+=2 if src[j]=='\\' else 1
            out.append(src[i:j+1]);i=j+1
        elif src.startswith('//',i):
            j=src.find('\n',i);i=n if j<0 else j
        elif src.startswith('/*',i):
            j=src.find('*/',i+2);i=n if j<0 else j+2
        else: out.append(c);i+=1
    lines=[l.rstrip() for l in ''.join(out).split('\n')]
    return '\n'.join(l for l in lines if l.strip())+'\n'
for a,b in zip(sys.argv[1::2],sys.argv[2::2]):
    open(b,'w').write(strip(open(a).read()))
