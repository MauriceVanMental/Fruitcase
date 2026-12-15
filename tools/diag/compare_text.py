import struct,sys
def text(path):
    f=open(path,'rb').read(); pe=struct.unpack_from('<I',f,0x3c)[0]; ns=struct.unpack_from('<H',f,pe+6)[0]; osz=struct.unpack_from('<H',f,pe+20)[0]
    for i in range(ns):
        name,vs,va,rs,ra=struct.unpack_from('<8sIIII',f,pe+24+osz+i*40)
        if name.rstrip(b'\0')==b'.text': return va,f[ra:ra+rs]
a=text(sys.argv[1]); b=text(sys.argv[2]); print('text va',hex(a[0]),hex(b[0]),'identical' if a==b else 'DIFFERENT')
