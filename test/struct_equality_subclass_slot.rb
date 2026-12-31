# An object of a Struct's subclass in a slot of the Struct's own class: == and eql? compare the classes too.
class P1 < Struct.new(:x); end
class Q1 < P1; end
class Q21 < P1; end
class P1
  def twin(o) = self == o
  def twe(o) = eql?(o)
end
a = ARGV.empty? ? Q1.new(1) : P1.new(1)
b = ARGV.empty? ? P1.new(1) : Q1.new(1)
c = ARGV.empty? ? Q1.new(1) : Q21.new(1)
p a == b, a == c, a != b, a.eql?(b), a == Q1.new(1), Q1.new(1) == a, P1.new(1) == a, a.eql?(Q1.new(1))
p a.twin(b), a.twin(c), a.twe(b), a.twe(c), Q1.new(1).twin(P1.new(1))
class P2 < Struct.new(:x)
  def self.o = new(0)
end
class Q2 < P2
  def self.o = super
end
p Q2.o == Q2.new(0), Q2.new(0) == Q2.o, Q2.o == P2.o, P2.o != Q2.o, Q2.o.eql?(Q2.new(0)), Q2.o == Q2.o, [Q2.o].include?(Q2.new(0)), Q2.o.hash == Q2.new(0).hash
case Q2.o
when Q2.new(0) then p :hit
else p :miss
end
