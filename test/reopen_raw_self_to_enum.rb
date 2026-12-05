# to_enum(:m) on self in a method of a reopened Range, Float, Symbol or
# NilClass, whose self is the raw value: the generator's fiber holds self
# by value.
class Range
  def ib
    return to_enum(:ib) unless block_given?
    each { |x| yield x * 2 }
  end
  def ends
    return to_enum(:ends) unless block_given?
    yield first
    yield last
    self
  end
end
p (1..3).ib.to_a, (1..3).ib.class, (4...6).ends.to_a
e = (1..2).ib
p e.next, e.next
p (1..3).ib { |x| x }
class Float
  def halves
    return to_enum(:halves) unless block_given?
    yield self / 2
    yield self / 4
  end
end
p 2.0.halves.to_a
class Symbol
  def chars_each
    return to_enum(:chars_each) unless block_given?
    to_s.each_char { |ch| yield ch }
  end
end
p :ab.chars_each.to_a
class NilClass
  def nothing
    return to_enum(:nothing) unless block_given?
    yield 1
  end
end
p nil.nothing.to_a
