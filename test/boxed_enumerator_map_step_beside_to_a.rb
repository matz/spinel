# map(&:sym) on an Enumerator the program holds boxed, where another class has a
# to_a of its own (to_set brings Set's): the block binds a step as the step gave it.
class Bag
  include Enumerable
  def initialize(a = [3, 1, 2]) = @a = a
  def each(&b)
    @a.each(&b)
  end
  def pairs(n)
    return to_enum(:pairs, n) unless block_given?
    yield [3, 1]
    yield [1, 2]
  end
  def twos(n)
    return to_enum(:twos, n) unless block_given?
    yield 3, 1
    yield [1, 2]
  end
end
b = Bag.new
p b.entries, b.to_set.size
p b.pairs(2).map(&:first)
p b.pairs(2).map(&:size)
p b.pairs(2).map { |*x| x }
p b.pairs(2).flat_map(&:reverse)
p b.twos(2).map { |*x| x }
p b.twos(2).map { |x| x }
class Sub < Bag
end
class Base
  def each
  end
end
