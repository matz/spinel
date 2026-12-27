# Which method a class's bare call of a top-level def's name runs, by the classes and modules that may share its chain
def bump(i) = (@n ||= []) << i
class A; def go = bump(1); end
class B < A; def bump(i) = "B#{i}"; end
p A.new.go, B.new.go
module Mx; def bump(i) = "Mx#{i}"; end
class C; def go = bump(2); end
p C.new.go
class D < C; include Mx; end
p D.new.go
class E1; def go = bump(3); end
Alias = E1
class F < Alias; def bump(i) = "F#{i}"; end
p E1.new.go, F.new.go
class G; def go = bump(4); end
p G.new.go
g = G.new
def g.zork = 1
p g.go
class H; def go = bump(5); end
class H2 < H; attr_reader :zz; define_method(:bump) { |i| "H2#{i}" }; end
p H.new.go, H2.new.go
class I; def go = bump(6); end
class I2 < I; %w[bump other].each { |n| define_method(n) { |i| n + i.to_s } }; end
p I.new.go, I2.new.go
Pt = Struct.new(:a)
class J < Pt; def go = bump(7); end
p J.new(1).go
class L; def go = bump(8); end
class L; def self.make = Class.new(L) { def bump(i) = "anon#{i}" }; end
p L.new.go, L.make.new.go
class N; class << self; def go = bump(9); def bump(i) = "N.#{i}"; end; end
class O; class << self; def go = bump(10); end; end
class O2 < O; def self.bump(i) = "O2.#{i}"; end
p N.go, O.go, O2.go
m = method(:bump)
p m.call(11), [12].map(&m), [13].each_with_index.map { |x, i| m.(x) }.size
p bump(14)
module Ext; def bump(i) = "Ext#{i}"; end
class Q; def go = bump(15); end
q = Q.new
q.extend(Ext)
p q.go, Q.new.go
