# a copy made by the parent's methods is of the child's size
require "strscan"
module Me; def md = dup; end
class P < StringScanner; include Me; def me = dup; end
class S < P; attr_accessor :own, :a, :b, :c; end
s = S.new("def"); s.own = [2]; s.a = "x"; s.b = 7; s.c = 1.5
k = []
100.times { k << s.me << s.md }
x = k.last; p x.class, x.own, x.a, x.b, x.c
