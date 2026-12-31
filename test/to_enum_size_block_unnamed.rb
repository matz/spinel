# The size block of to_enum with no method name, or with __method__, gives the Enumerator's size.
class List
  include Enumerable
  def initialize(a) = @a = a
  def size = @a.size
  def each
    return to_enum { size } unless block_given?
    @a.each { |x| yield x }
  end
  def pairs
    return to_enum(__method__) { @a.size - 1 } unless block_given?
    @a.each_cons(2) { |x, y| yield x, y }
  end
  def times(n)
    return enum_for(__method__, n) { size * n } unless block_given?
    n.times { @a.each { |x| yield x } }
  end
end
l = List.new([1, 2, 3])
p l.each.size, l.each.to_a, l.each.next, l.each.with_index(1).size
p l.pairs.size, l.pairs.to_a, l.times(2).size, l.times(2).to_a
p l.to_enum.size, l.to_enum { 7 }.size, l.each_slice(2).to_a

class Plain
  def initialize(n) = @n = n
  def each
    return enum_for { @n } unless block_given?
    @n.times { |i| yield i }
  end
end
e = Plain.new(4).each
p e.size, e.to_a, Plain.new(0).each.size

module Walk
  def walk
    return to_enum(__method__) { count_all } unless block_given?
    yield 1
    yield 2
  end
end
class Walker
  include Walk
  def count_all = 2
end
p Walker.new.walk.size, Walker.new.walk.to_a

def steps(n)
  return to_enum(__method__, n) { n * 2 } unless block_given?
  n.times { |i| yield i; yield(-i) }
end
p steps(3).size, steps(2).to_a

# a class's own to_enum takes what the program wrote
class Own
  def to_enum = :mine
  def enum_for(*a, &b) = [a, b&.call]
  def go = to_enum { 3 }
  def go2 = enum_for { 3 }
  def go3 = enum_for(__method__) { 3 }
end
p Own.new.go, Own.new.go2, Own.new.go3
def made(x) = x.enum_for { 5 }
p made(Own.new), made(l).to_a, made([8, 9]).to_a
