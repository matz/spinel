# `def hash` on Rational, Regexp or another class whose methods are held
# on Object leaves the hash of a value of any other class as it was.
class Rational
  def hash = 77
end
class Regexp
  def hash = 78
end
class Plain; end
class Own
  attr_reader :n
  def initialize(n) = @n = n
  def hash = n.hash
  def eql?(o) = o.is_a?(Own) && n == o.n
end

p 1r.hash, /a/.hash
p [1r, 2][0].hash, [/a/, 2][0].hash
p 2.hash == 2.hash, "ab".hash == "a#{"b"}".hash, 1.hash == 2.hash
vals = [2, 2.5, "ab", :ab, nil, true, [1, "x"], {a: 1}, 1..2, Complex(1, 2)]
vals.each { |v| p v.hash == v.dup.hash }
p [2, "a"][0].hash == 2.hash, [2, "a"][1].hash == "a".hash
k = Plain.new
p k.hash == k.hash, [k, 1][0].hash == k.hash, k.hash == Plain.new.hash
p Own.new(3).hash == 3.hash
h = {Own.new(3) => "o", 2 => "i", "ab" => "s", [1, "x"] => "a", nil => "n"}
p h[Own.new(3)], h[2], h["ab"], h[[1, "x"]], h[nil]
p [1, 1, "a", "a", :b].uniq, [2, "a"].hash == [2, "a"].hash

# a Struct and a Data keep the hash of their members
Pair = Struct.new(:a, :b)
Point = Data.define(:x)
class Bumped < Struct.new(:a)
  def hash = super + 1
end
class Kept
  def hash = super
end
s = Pair.new(Pair.new(1, "x"), [2])
w = Pair.new(Pair.new(1, "x"), [2])
p s.hash == w.hash, [s, 1][0].hash == w.hash, Pair.new(1, 2).hash == Pair.new(1, 3).hash
p({ s => 1 }[w], [s, w, 2].uniq.size)
d = Point.new(3)
p [d, 1][0].hash == Point.new(3).hash, { d => 5 }[Point.new(3)]
p [Bumped.new(3), 1][0].hash == Bumped.new(3).hash, Bumped.new(3).hash == Bumped.new(4).hash
t = Kept.new
p t.hash == t.hash, [t, 1][0].hash == t.hash, t.hash == Kept.new.hash
