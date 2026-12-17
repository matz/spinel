# A block given to the each of a stored Enumerator over a method of the
# program (enum_for) reaches the method with its own arity, parameters and
# lambda?, as in CRuby, where each hands the block to the method itself (a
# Method's proc answers the Method's parameters): a
# method that picks its form by the block's arity (Set#divide) sees the
# right one. An Enumerator walked another way (next, with_index) hands the
# method a block of the generator's own, whose arity is -1 as CRuby's is.
class Bag
  def initialize(a)
    @a = a
  end
  def walk(&blk)
    return enum_for(:walk) unless block_given?
    p [blk.arity, blk.lambda?, blk.parameters]
    @a.each { |x| yield x }
    self
  end
  def count_args(&blk)
    return enum_for(:count_args) unless block_given?
    p blk.arity
    @a.each { |x| yield x }
    self
  end
end
b = Bag.new([1, 2])
b.walk { |x, y| }
e = b.walk
e.each { |x, y| }
e.each { |x| }
e.each { |*x| }
e.each { }
pr = proc { |x, y| }
e.each(&pr)
b.walk(&pr)
def two(x, y = nil) = nil
e.each(&method(:two))
e2 = b.count_args
p e2.next
e2.with_index { |x, i| }
e2.each { |x, y| }
