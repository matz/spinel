# A == a class gets later in the program: until its def has run, == is
# Object's, the identity, whichever way the call reaches it.
class Tag
  attr_reader :n
  def initialize(n) = @n = n
end

def forms(s, t)
  [s == t, s != t, s == s, s === t, s === s, (case s when t then :same else :other end)]
end

def beside_a_number(s) = [1 == s, 1 != s, s == 1, 1.0 == s, "a" != s]

s = Tag.new(1)
t = Tag.new(1)
p s == t, s != t, s == s, s === t
p forms(s, t), beside_a_number(s)
p 1 == s, 1 != s
p [s] == [t], [s].include?(t), [s, t].index(t)

class Tag
  def ==(other) = other.is_a?(Tag) ? n == other.n : n == other
end

p s == t, s != t, s == s, s === t
p forms(s, t), beside_a_number(s)
p 1 == s, 1 != s
p [s] == [t], [s].include?(t), [s, t].index(t)

class Tag
  remove_method :==
end

p s == t, s != t, s == s, s === t
p forms(s, t), beside_a_number(s)

# in the class body itself
class Cell
  attr_reader :n
  def initialize(n) = @n = n
  p new(1) == new(1), new(3) == 3, 3 == new(3)
  def ==(other) = other.is_a?(Cell) ? n == other.n : n == other
  p new(1) == new(1), new(3) == 3, 3 == new(3), 4 != new(3)
end

# where the program, a condition or a method decides whether the def runs
class Gate
  attr_reader :n
  def initialize(n) = @n = n
end
a = Gate.new(2)
b = Gate.new(2)
p a == b, a === b, (case a when b then 1 else 2 end)
if ARGV.empty?
  class Gate
    def ==(other) = n == other.n
  end
end
p a == b, a === b, (case a when b then 1 else 2 end)

class Slot
  attr_reader :n
  def initialize(n) = @n = n
end
def open_slot = Slot.class_eval { def ==(other) = other.is_a?(Slot) && n == other.n }
def slots(x, y) = [x == y, x != y, 2 == x, x == 2, x === y]
x = Slot.new(2)
y = Slot.new(2)
p slots(x, y)
open_slot
p slots(x, y)
3.times { |i| p x == y; p y != x if i == 1 }
