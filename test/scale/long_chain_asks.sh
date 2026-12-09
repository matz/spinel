#!/bin/sh
# N call sites that ask String's chain, N/2 reopenings each including a
# module, for a name String undefines and its method_missing answers; the
# modules define other names, so the definitions of the asked name stay
# fixed while the chain grows with N.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  m = int(N / 2); if (m < 1) m = 1
  for (i = 0; i < m; i++) {
    printf "module Ext%d; def ext%d = %d; end\n", i, i, i
    printf "class String; include Ext%d; def str_helper%d = %d; end\n", i, i, i
  }
  print "class String"
  print "  def method_missing(name, *args) = name == :upcase ? 7 : super"
  print "  def respond_to_missing?(name, priv = false) = name == :upcase || super"
  print "  undef_method :upcase"
  print "end"
  print "class C0; def upcase = 1; def method_missing(name, *args) = name == :zz ? 3 : super; def respond_to_missing?(name, priv = false) = name == :zz || super; end"
  for (i = 0; i < N; i++) printf "def site%d(x) = (x.even? ? \"s%d\" : C0.new).upcase\n", i, i
  print "t = 0"
  for (i = 0; i < N; i++) printf "t += site%d(%d)\n", i, i
  print "p t"
}'
