#!/bin/sh
# Regression scale check for #13968: shared-module mixin DAGs (both symmetric
# and asymmetric, plus guarded includes and super/constant lookup) must stay
# polynomial in the number of modules and edges, not exponential in the number
# of paths through included modules.
set -eu
spinel=$1
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-mixin-dag.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

gen_sym() {
  n=$1
  printf 'module A0; C0 = 1; def m0; 1; end; end\n'
  printf 'module B0; def m1; 2; end; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module A%s; include A%s; include B%s; end\n' "$i" "$prev" "$prev"
    printf 'module B%s; include A%s; include B%s; end\n' "$i" "$prev" "$prev"
    i=$((i + 1))
  done
  printf 'class D; include A%s; def m0; super + 1; end; end\n' "$n"
  printf 'p [A%s.ancestors.size, D.new.m0, D::C0]\n' "$n"
}

gen_asym() {
  n=$1
  printf 'module X0; CX = 1; def fx; 10; end; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module Y%s; include X%s; end\n' "$i" "$prev"
    printf 'module X%s; include Y%s; include X%s; end\n' "$i" "$i" "$prev"
    i=$((i + 1))
  done
  printf 'class E; include X%s; include X0 unless include?(X0); def fx; super + 1; end; end\n' "$n"
  printf 'p [X%s.ancestors.size, E.new.fx, E::CX]\n' "$n"
}

measure_total() {
  src=$1
  out=$2
  ( ulimit -t 20; "$spinel" -c -o "$out" "$src" ) 2> "$tmp/work"
  awk '$1 == "spinel-work:" { print $2; found = 1 } END { exit !found }' "$tmp/work"
}

measure_step() {
  step=$1
  awk -v s="$step" '$1 == "spinel-work-step:" && $2 == s { t += $3; found = 1 } END { if (!found) exit 1; print t }' "$tmp/work"
}

check_ratio() {
  label=$1
  a=$2
  b=$3
  lim=$4
  awk -v l="$label" -v a="$a" -v b="$b" -v lim="$lim" 'BEGIN {
    if (a <= 0 || b <= 0) {
      printf "scale-test: FAIL (%s: bad work counts %d, %d)\n", l, a, b
      exit 1
    }
    r = b / a
    printf "scale-test: %s at 2x the depth is %.2fx (%d, %d units; limit %.2f)\n", l, r, a, b, lim
    exit (r > lim)
  }' || { echo "scale-test: FAIL ($label grew super-polynomially; see #13968)" >&2; exit 1; }
}

gen_sym 12 > "$tmp/s12.rb"
gen_sym 24 > "$tmp/s24.rb"
sa=$(measure_total "$tmp/s12.rb" "$tmp/s12.c")
sea=$(measure_step an_elab_record)
sda=$(measure_step elab_mixin_dups)
sb=$(measure_total "$tmp/s24.rb" "$tmp/s24.c")
seb=$(measure_step an_elab_record)
sdb=$(measure_step elab_mixin_dups)
check_ratio "mixin DAG compile work" "$sa" "$sb" 6.00
check_ratio "mixin DAG an_elab_record work" "$sea" "$seb" 6.00
check_ratio "mixin DAG elab_mixin_dups work" "$sda" "$sdb" 6.00

gen_asym 12 > "$tmp/a12.rb"
gen_asym 24 > "$tmp/a24.rb"
aa=$(measure_total "$tmp/a12.rb" "$tmp/a12.c")
ab=$(measure_total "$tmp/a24.rb" "$tmp/a24.c")
check_ratio "asymmetric mixin DAG compile work" "$aa" "$ab" 6.00

# Sparse single-edge mixin chain (M0..MN) and prepend-only superclass hierarchy
# (C0..CN, each prepending a distinct leaf module): must stay linear in N.
gen_chain() {
  n=$1
  printf 'module M0; def m0; 1; end; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module M%s; include M%s; end\n' "$i" "$prev"
    i=$((i + 1))
  done
  printf 'class ChainC; include M%s; end\np ChainC.new.m0\n' "$n"
}

gen_prep_hier() {
  n=$1
  printf 'module P0; end\nclass H0; prepend P0; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module P%s; end\nclass H%s < H%s; prepend P%s; end\n' "$i" "$i" "$prev" "$i"
    i=$((i + 1))
  done
  printf 'p H%s.ancestors.size\n' "$n"
}

gen_chain 40 > "$tmp/c40.rb"
gen_chain 80 > "$tmp/c80.rb"
ca=$(measure_total "$tmp/c40.rb" "$tmp/c40.c")
cda=$(measure_step elab_mixin_dups)
cb=$(measure_total "$tmp/c80.rb" "$tmp/c80.c")
cdb=$(measure_step elab_mixin_dups)
check_ratio "single-edge mixin chain elab_mixin_dups work" "$cda" "$cdb" 3.00

gen_prep_hier 30 > "$tmp/p30.rb"
gen_prep_hier 60 > "$tmp/p60.rb"
pa=$(measure_total "$tmp/p30.rb" "$tmp/p30.c")
pda=$(measure_step elab_mixin_dups)
pb=$(measure_total "$tmp/p60.rb" "$tmp/p60.c")
pdb=$(measure_step elab_mixin_dups)
check_ratio "prepend-only hierarchy elab_mixin_dups work" "$pda" "$pdb" 3.00

# Multi-arg diamond DAG (`include MA_{i-1}, MB_{i-1}`): must stay on LrChain and scale polynomially.
gen_multi() {
  n=$1
  printf 'module MA0; MC0 = 1; def mm0; 1; end; end\n'
  printf 'module MB0; def mm1; 2; end; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module MA%s; include MA%s, MB%s; end\n' "$i" "$prev" "$prev"
    printf 'module MB%s; include MB%s, MA%s; end\n' "$i" "$prev" "$prev"
    i=$((i + 1))
  done
  printf 'class MD; include MA%s, MB%s; def mm0; super + 1; end; end\n' "$n" "$n"
  printf 'p [MA%s.ancestors.size, MD.new.mm0, MD::MC0]\n' "$n"
}

gen_multi 12 > "$tmp/m12.rb"
gen_multi 24 > "$tmp/m24.rb"
ma=$(measure_total "$tmp/m12.rb" "$tmp/m12.c")
mb=$(measure_total "$tmp/m24.rb" "$tmp/m24.c")
check_ratio "multi-arg mixin DAG compile work" "$ma" "$mb" 6.00

# Dynamic mixin diamond with conditional constant write (exercises r->collect memoization).
gen_dyn_const() {
  n=$1
  printf 'module DEmpty; end\nclass DCLeaf; def v; 1; end; end\n'
  printf 'module DA0; CX = DCLeaf if ARGV[0] == "y"; end\n'
  printf 'module DB0; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module DA%s; include DA%s; include DB%s; include DEmpty if ARGV[0] == "z"; end\n' "$i" "$prev" "$prev"
    printf 'module DB%s; include DA%s; include DB%s; include DEmpty if ARGV[0] == "z"; end\n' "$i" "$prev" "$prev"
    i=$((i + 1))
  done
  printf 'class DConstC; include DA%s; end\n' "$n"
  printf 'p (DConstC::CX.new.v rescue 0)\n'
}

gen_dyn_const 12 > "$tmp/dc12.rb"
gen_dyn_const 24 > "$tmp/dc24.rb"
dca=$(measure_total "$tmp/dc12.rb" "$tmp/dc12.c")
dcb=$(measure_total "$tmp/dc24.rb" "$tmp/dc24.c")
check_ratio "dynamic diamond constant-candidate compile work" "$dca" "$dcb" 6.00

# A diamond whose includes are all under a run-time condition: the guard of
# the module at the bottom, in each module above it, joins each include that
# hands it on under that include's own condition, so a guard written out in
# full held two copies of the level below and doubled per level (14x the C
# per four levels). The work counts do not see the text, so this leg
# compares the bytes of the C: the guards of the n^2 pairs of modules, each
# of a bounded size (anc_guard_named), 3.2x at 2x the depth.
gen_cond_diamond() {
  n=$1
  printf 'module KLeaf; end\nmodule KOther; end\n'
  printf 'module KA0; include KLeaf if ARGV.size == 0; end\n'
  printf 'module KB0; include KOther if ARGV.size > 5; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module KA%s; include KA%s if ARGV.size < 3; include KB%s if ARGV.size < 4; end\n' "$i" "$prev" "$prev"
    printf 'module KB%s; include KA%s if ARGV.size < 2; include KB%s if ARGV.size < 5; end\n' "$i" "$prev" "$prev"
    i=$((i + 1))
  done
  printf 'class KTop; include KA%s if ARGV.size < 6; end\n' "$n"
  printf 'p KTop.include?(KLeaf), KTop.include?(KOther), KTop.ancestors.size\n'
}

gen_cond_diamond 12 > "$tmp/cd12.rb"
gen_cond_diamond 24 > "$tmp/cd24.rb"
measure_total "$tmp/cd12.rb" "$tmp/cd12.c" > /dev/null
measure_total "$tmp/cd24.rb" "$tmp/cd24.c" > /dev/null
cda=$(wc -c < "$tmp/cd12.c")
cdb=$(wc -c < "$tmp/cd24.c")
check_ratio "all-conditional diamond C bytes" "$cda" "$cdb" 4.50

# A class method's visibility asked through a class held in a parameter, where
# the class extends the top of a diamond of modules that lack the name: each
# module is asked once per question, not once per path.
gen_vis() {
  n=$1
  printf 'module VA0; end\nmodule VB0; end\n'
  i=1
  while [ "$i" -le "$n" ]; do
    prev=$((i - 1))
    printf 'module VA%s; include VA%s; include VB%s; end\n' "$i" "$prev" "$prev"
    printf 'module VB%s; include VA%s; include VB%s; end\n' "$i" "$prev" "$prev"
    i=$((i + 1))
  done
  printf 'class VParent; def self.x = 1; private_class_method :x; end\n'
  printf 'class VChild < VParent; extend VA%s; end\nclass VOther; def self.x = 2; end\n' "$n"
  printf 'def vgo(k)\n  k.x\nrescue NoMethodError\n  0\nend\np vgo(VChild), vgo(VOther), vgo(VParent)\n'
}

gen_vis 12 > "$tmp/v12.rb"
gen_vis 24 > "$tmp/v24.rb"
va=$(measure_total "$tmp/v12.rb" "$tmp/v12.c")
vb=$(measure_total "$tmp/v24.rb" "$tmp/v24.c")
check_ratio "class-value visibility over a mixin DAG work" "$va" "$vb" 3.00
