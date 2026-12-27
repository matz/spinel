# <=> of a reopened NilClass on nil itself and on a variable that is nil or
# an object, whose class has <=> or has Object's.
class NilClass
  def <=>(o) = o
end

class Plain; end

class Ranked
  attr_reader :rank
  def initialize(rank) = @rank = rank
  def <=>(o) = rank <=> o.rank
end

class Sub < Plain
  def <=>(o) = :sub
end

Pair = Struct.new(:a, :b)

def plain(i) = i > 0 ? Plain.new : nil
def ranked(i) = i > 0 ? Ranked.new(2) : nil
def pair(i) = i > 0 ? Pair.new(1, 2) : nil
def either(i) = i > 1 ? Sub.new : i > 0 ? Plain.new : nil

p(nil <=> 6)
p(plain(0) <=> 6, plain(0) <=> "s", plain(1) <=> 6)
x = plain(1)
p(x <=> x)
p(ranked(0) <=> 1.5, ranked(1) <=> Ranked.new(3))
p(pair(0) <=> [1], pair(1) <=> Pair.new(1, 2), pair(1) <=> Pair.new(1, 3))
p(either(0) <=> :a, either(1) <=> :a, either(2) <=> :a)
p plain(0).send(:<=>, 4)
