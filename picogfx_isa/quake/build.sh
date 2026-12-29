#!/bin/sh
# PGQUAKE.EXE: Quake for the PicoGFX. Needs Open Watcom 2 (WATCOM set) and
# id's source: git clone https://github.com/id-Software/Quake, commit bf4ac424 (GPL 2).
# sh build.sh .../Quake/WinQuake [PGQUAKE.EXE]
# CHECK=1 sh build.sh .../Quake/WinQuake: PGCHECK.EXE, which has Quake's own renderer too and compares (check.c)
set -eu
here=$(cd "$(dirname "$0")" && pwd); id=$(cd "$1" && pwd); exe=${2:-$here/../demo/$([ "${CHECK:-}" ] && echo PGCHECK || echo PGQUAKE).EXE}
case $exe in /*) ;; *) exe=$PWD/$exe ;; esac
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT; cd "$out"
export INCLUDE="$WATCOM/h" PATH="$PATH:$WATCOM/binl64:$WATCOM/binw"
flags="-zq -ei -bt=dos -mf -5r -ox -fp5 -fpi87 -w1 -wcd=127 -wcd=131 -wcd=138 -wcd=1180"
{ echo "system causeway"; echo "option quiet, eliminate, stack=512k"; echo "name $exe"; } > link
for f in chase cl_demo cl_input cl_main cl_parse cl_tent cmd common console crc cvar host host_cmd keys mathlib menu \
    model net_loop net_main net_none pr_cmds pr_edict pr_exec sbar screen sv_main sv_move sv_phys sv_user view wad world zone \
    cd_null snd_dma snd_mix snd_mem snd_dos; do
    wcc386 $flags -I"$id" -fo=$f.o "$id/$f.c"; echo "file $f.o" >> link
done
if [ "${CHECK:-}" ]; then
    for f in d_edge d_fill d_init d_modech d_part d_polyse d_scan d_sky d_sprite d_surf d_vars d_zpoint nonintel draw \
        r_aclip r_alias r_bsp r_draw r_edge r_efrag r_light r_main r_misc r_part r_sky r_sprite r_surf r_vars; do
        wcc386 $flags -fi="$here/soft.h" -I"$id" -fo=$f.o "$id/$f.c"; echo "file $f.o" >> link
    done
    flags="$flags -dPGQ_CHECK"
    wcc386 $flags -I"$id" -fo=check.o "$here/check.c"; echo "file check.o" >> link
fi
for f in card r_card d_card pc; do wcc386 $flags -I"$id" -fo=$f.o "$here/$f.c"; echo "file $f.o" >> link; done
wlink @link
ls -l "$exe"
