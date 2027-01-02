# The count of a `super` with arguments into proc or lambda is the compiler's own: a program's Integer#>, Integer#to_s,
# String#+ and Array#size do not change it.
class Counting
  def proc(*a, &b) = super
  def lambda(*a) = super { 3 }
end

class Integer
  def >(o) = false
  def to_s(*) = "n"
end
class String
  def +(o) = "plus"
end
class Array
  def size = 0
end

def message
  yield.call
rescue ArgumentError => e
  e.message
end
c = Counting.new
puts message { c.proc(1, 2) { 4 } }, message { c.lambda(1) }
p message { c.lambda }, 1 > 0, [1].size
