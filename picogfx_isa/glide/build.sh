#!/bin/sh
# Builds demo/GLIDE2X.OVL with Open Watcom 2 ($WATCOM set, its programs in the PATH). TRACE=20: a driver that writes what every 20th
# picture does to C:\GLIDE.LOG
set -eu
cd "$(dirname "$0")"
out="${OUT:-../demo/GLIDE2X.OVL}"
work="$(mktemp -d)"
"${PYTHON:-python3}" - "$work" <<'P'
import re,sys
work=sys.argv[1]
have={}
for name in re.findall(r"FN\(\w+\) (\w+)\(",open("glide2x.c").read()):have[name.upper()]=name
with open(work+"/others.h","w") as c,open(work+"/glide.lnk","w") as l:
    l.write("format os2 le dll\noption quiet, nodefaultlibs\n")
    for full in open("names.txt").read().split():
        name,size=full[1:].split("@")
        if name not in have:
            have[name]=name
            n=int(size)//4
            c.write("FN(int) %s(%s){%sLOG(put_s(\"%s\"))return 0;}\n"%(name,",".join("int p%d"%i for i in range(n)) or "void","".join("(void)p%d;"%i for i in range(n)),name))
        l.write("export '%s'='_%s@%s'\n"%(full,have[name],size))
P
wcc386 -q -bt=dos -5s -fp5 -fpi87 -mf -s -zl -wx -wcd=202 -ox ${TRACE:+-dTRACE=$TRACE} -i="${INCLUDE:-$WATCOM/h}" -i="$work" -fo="$work/glide2x.o" glide2x.c
wlink @"$work/glide.lnk" name "$out" file "$work/glide2x.o"
ls -l "$out"
rm "$work/others.h" "$work/glide.lnk" "$work/glide2x.o"; rmdir "$work"
