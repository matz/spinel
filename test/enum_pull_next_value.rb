# A `next` in the block of find, detect or take_while pulled from an
# Enumerator answers the test for that element, as the block's value.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return enum_for(:each) unless block_given?
    @a.each { |x| yield x }
    self
  end
end
p(Coll.new(3, 1, 2).take_while { |x| next :nx if x == 1; x })
p(Coll.new(3, 1, 2).take_while { |x| next false if x == 1; x })
p(Coll.new(3, 1, 2).find { |x| next true if x == 1; false })
p(Coll.new(3, 1, 2).detect { |x| next if x == 3; x == 2 })
e = [4, 5, 6].each
p(e.find { |x| next x == 5 })
p(e.take_while { |x| next true if x < 6; false })
class Pairs
  include Enumerable
  def each
    yield 1, :a
    yield 2, :b
  end
end
p(Pairs.new.take_while { |x| next true if x == [1, :a]; false })
def b(x) = [x, 1][0]
p(b(Coll.new(3, 1, 2)).take_while { |x| next :nx if x == 1; x })
