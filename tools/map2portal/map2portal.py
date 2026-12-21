#!/usr/bin/env python3
"""[reconstructed] TrenchBroom metadata -> PreyTech 1998 portal-sector map."""
import argparse, re

def convert(src):
    out=['version 1']
    for line in open(src, encoding='utf8'):
        line=line.strip()
        if not line or line.startswith('//'): continue
        m=re.match(r'(sector|creature|portal|mirror_floor|light|spawn|trigger|destructible_wall)\s+(.*)',line)
        if m: out.append(m.group(1)+' '+m.group(2))
    return '\n'.join(out)+'\n'
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('input');p.add_argument('output');a=p.parse_args();open(a.output,'w',encoding='utf8').write(convert(a.input))
