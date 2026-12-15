# A class that includes Comparable or Enumerable and defines a name the
# module has too (==, to_a, first, min, include?, between?): a written call
# in a method body runs the definition in force when it runs, as for a
# class with no such module, not the class's last one.
class W
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = n == o.n
  def <=>(o) = n <=> o.n
  def between?(a, b) = :own_between
  def clamp(a, b) = :own_clamp
end
class V
  attr_reader :n
  def initialize(n) = @n = n
  def to_a = [n]
  def first = :own_first
  def include?(x) = :own_include
  def min = :own_min
  def each
    yield n
  end
  include Enumerable
end
def eq(a, b) = a == b
def bt(a) = a.between?(a, a)
def cl(a) = a.clamp(a, a)
def ta(a) = a.to_a
def fi(a) = [a.first, a.include?(1), a.min]
w = W.new(1)
v = V.new(1)
l = -> { [w == W.new(1), w.between?(w, w), v.to_a, v.first] }
p eq(w, W.new(1)), bt(w), cl(w), ta(v), fi(v), l.call
p w == W.new(1), v.to_a, w < W.new(2), v.sort, v.count
class W
  def ==(o) = false
  def between?(a, b) = :second_between
  def clamp(a, b) = :second_clamp
end
class V
  def to_a = [n, n]
  def first = :second_first
  def include?(x) = :second_include
  def min = :second_min
end
p eq(w, W.new(1)), bt(w), cl(w), ta(v), fi(v), l.call
p w == W.new(1), v.to_a, w < W.new(2), v.sort, v.count
