# An attr reader called with a splat counts what it holds.
class C; attr_accessor :a, :b; def initialize = (@a = 1; @b = nil); end
def t; p yield; rescue => e; puts "#{e.class}: #{e.message}"; end
c = C.new
x = [1, 2]; em = []
t { c.a(*[1, 2]) }
t { c.a(*[]) }
t { c.a(*x) }
t { c.a(*em) }
t { c.a(*nil) }
t { c.a(1, *x) }
t { c.a(*[1], 2) }
t { c.send(:a, *[1, 2]) }
t { c.public_send(:a, *x) }
t { c&.a(*x) }
t { c.a(*x) + 1 }
t { c.a(*[1, 2]) + 1 }
t { c.a(**{}) }
t { c.a(k: 1) }
c.a(*x) rescue puts "e1"
c.a(*[1]) rescue puts "e2"
c.a(*em)
d = [c, 3][ARGV.size]
t { d.a(*[1, 2]) }
t { d.a(*x) }
t { d.a(*em) }
class C; def z(*r) = a(*r); def y = a(*[1]); end
t { c.z }
t { c.z(1) }
t { c.y }
S = Struct.new(:q)
s = S.new(4)
t { s.q(*[1, 2]) }
t { s.q(*x) }
t { s.q(*em) }
s.q(*[1]) rescue puts "e3"
t { c.method(:a).call(*x) }
t { c.a(*x, &nil) }
