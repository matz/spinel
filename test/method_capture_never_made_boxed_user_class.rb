class A; def hi = 1; end
class B; def hi = 2; end
o = [A.new, B.new].first
p (o.method(:zzz) rescue $!.class)
q = [A.new, 1].first
p (q.method(:zzz=) rescue $!.class)
t = [Object.new, 1].first
p (t.method(:zzz) rescue $!.class)
