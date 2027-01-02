# A constant written an empty Array and filled with objects later is an Array of them, as a local so filled is:
# each read, push, copy and alias of it is of that kind, and what it is given of another class keeps it boxed.
class P
  attr_reader :n
  def initialize(n) = @n = n
  def inspect = "P#{@n}"
  def <=>(o) = n <=> o.n
  include Comparable
end
class Q < P; end
class R
  def n = 7
  def inspect = "R"
end

AS1 = []
AS1 << P.new(3) << Q.new(1) << P.new(2)
p AS1.sort, AS1.min, AS1.sort_by(&:n), AS1.include?(AS1[1]), AS1.index(AS1[2])
AS1.delete(AS1[1])
p AS1
AS1.concat([Q.new(5)])
AS1.unshift(P.new(0))
AS1.insert(1, Q.new(8))
p AS1, AS1.pop, AS1.shift, AS1.reverse, AS1.first(2), AS1 + [P.new(4)]
AS1.clear
p AS1, AS1.empty?

AS2 = []
def fill(a, n) = n.times { |i| a << P.new(i) }
def tot(a) = a.sum(&:n)
fill(AS2, 4)
p tot(AS2), AS2
AS2.map! { |x| Q.new(x.n + 1) }
p AS2, AS2.class, AS2.select { |x| x.n > 2 }, AS2.partition { |x| x.n.even? }
AS2.reject! { |x| x.n == 1 }
AS2[5] = P.new(50)
p AS2, AS2[4]
AS2[0] = nil
p AS2

AS3 = []
BS3 = []
AS3 << P.new(1)
p Object.const_get(:AS3), Object.const_get("BS3")
x = AS3
x << P.new(2)
y = x.dup
y << P.new(3)
p AS3, x, y, AS3.frozen?
AS3.freeze
begin; AS3 << P.new(4); rescue => e; p e.class, e.message; end
BS3.freeze
begin; BS3 << 1; rescue => e; p e.class, e.message; end

AS4 = []
p AS4, AS4.first, AS4.size
AS4 << P.new(1)
AS4 << R.new
p AS4, AS4.map(&:n)

AS5 = []
AS5 << P.new(1)
AS5 << nil
p AS5, AS5[1], AS5.compact
AS5 << 3
p AS5

module M
  AS = []
  def self.add(x) = AS << x
  def self.all = AS
  ROWS = []
  def self.row(a, b) = ROWS << [a, b]
end
M.add(P.new(1))
M.add(Q.new(2))
M.row(1, 2)
M.row(3, 4)
p M.all, M::AS, M::ROWS, M::ROWS.map(&:sum), M.all.equal?(M::AS)
M::AS.each_with_index { |a, i| p [a, i] }

# one class's objects alone, and a copy pushed to beside it
class Cell
  attr_reader :n
  def initialize(n) = @n = n
end
ONE = []
5.times { |i| ONE << Cell.new(i) }
ONE.push(Cell.new(9))
p ONE.size, ONE[0].n, ONE.map(&:n), ONE.sum { |x| x.n }
t = 0
ONE.each { |x| t += x.n }
p t, ONE.first.n, ONE.last.n, ONE[99]

TWO = []
was = TWO
copy = was.dup
copy << Cell.new(3)
TWO << Cell.new(4) << Cell.new(5)
p TWO.size, copy.size, copy[0].n, was.equal?(TWO)

THREE = []
kept = THREE.dup
kept << Cell.new(6)
THREE.freeze
p THREE.size, kept.size, THREE.frozen?
