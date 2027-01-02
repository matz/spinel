# A call with a splat and no receiver, of a method of the program's that has
# a builtin's name, passes the whole list: the method is the class's own,
# its superclass's or a module's.
LISTS = [[], [1], [1, 2, 3]]

module K
  def self.join(*a) = a
  def self.size(*a) = a
  def self.store(*a) = a
  def self.g(l) = [join(*l), size(*l), store(*l), join(0, *l)]
end
LISTS.each { |l| p K.g(l) }

class Up
  def count(*a) = a
  def self.fetch(*a) = a
  def strftime(*a) = a
  def sub(*a, &b) = [a, b&.call]
end
class Down < Up
  def g(l) = count(*l)
  def s(l) = strftime(*l)
  def in_block(l) = [0].map { count(*l) }
  def in_lambda(l) = -> { count(*l) }.call
  def with_block(l) = [0].map { sub(*l) { :blk } }
  def self.g(l) = fetch(*l)
end
LISTS.each { |l| p Down.new.g(l), Down.new.s(l), Down.new.in_block(l), Down.new.in_lambda(l), Down.new.with_block(l), Down.g(l) }

# defined below the caller
class Top
  def g(l) = index(*l)
end
class Under < Top
  def index(*a) = [:under, a]
end
LISTS.each { |l| p Under.new.g(l) }

module Mix
  def count(*a) = a
  def g(l) = count(*l)
  def from_class(l) = dig(*l)
end
class One
  include Mix
  def dig(*a) = [:one, a]
end
class Two
  include Mix
  def count(*a) = [:two, a]
  def dig(*a) = [:dug, a]
end
LISTS.each { |l| p One.new.g(l), Two.new.g(l), One.new.from_class(l), Two.new.from_class(l) }

module Own
  extend self
  def fetch(*a) = a
  def g(l) = fetch(*l)
end
LISTS.each { |l| p Own.g(l) }

# a block run with another self finds that one's
class Turn
  def count(*a) = a
  def g(l, t) = t.instance_eval { count(*l) }
end
p Turn.new.g([1], [1, 1, 2]), Turn.new.g([1, 2, 3], Turn.new)

# and under a builtin the builtin's answers
class Arr < Array
  def g(l) = count(*l)
end
p Arr[1, 1, 2].g([1]), Arr[1, 2].g([])
