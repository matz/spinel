# super into a builtin method, the superclass named by a constant holding it.
S = String
H = Hash
R = Range
A = Array
class Str < S
  def upcase = "<#{super}>"
  def <<(x) = super(x + "!")
  def initialize(x = "") = super(x + "?")
end
class Ha < H
  def [](k) = super(k.to_s)
  def key?(k) = super(k.to_s)
end
class Ra < R
  def size = super * 2
  def each = super { |x| yield x * 10 }
end
class Ar < A
  def initialize(n) = super(n, 0)
  def map = super { |x| x + 1 }
  def frozen? = !super
end
class Mid < A; end
class Deep < Mid
  def first(*) = super
  def frz = freeze.frozen?
  def include?(x) = super(x.to_i)
end
s = Str.new("ab")
s << "c"
p s, s.upcase, s.length
h = Ha.new
h["a"] = 1
p h[:a], h.key?(:a), h
r = Ra.new(1, 3)
p r.size, r.map { |x| x }
a = Ar.new(2)
p a, a.map, a.frozen?, a.size
d = Deep.new([1, 2, 3])
p d.first, d.first(2), d.include?("2"), d.frz, d.class.superclass.superclass
E = StandardError
T = Time
O = Object
class X < E
  def message = super + "!"
  def initialize(m = "d") = super("<#{m}>")
end
class Y < O
  def to_s = "Y" + super[0, 0]
  def ==(o) = super
end
class Z < T
  def <=>(o) = super
  def +(o) = super(o * 2)
  def strftime(f) = "z" + super
end
begin; raise X; rescue E => e; p e.message, e.class; end
p Y.new.to_s, Y.new == 1
z = Z.at(0)
p z.to_i, (z + 1).to_i, z <=> z, z.strftime("%S")
