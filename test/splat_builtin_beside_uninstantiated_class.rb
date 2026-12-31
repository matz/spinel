# a splat given to a builtin whose answer depends on the count (min answers an element, min(1) an Array), beside a class
# with a method of the name that the program makes no instance of
class Own
  def min(*a) = [:own, a]
  def max(*a) = [:own, a]
  def first(*a) = [:own, a]
  def last(*a) = [:own, a]
  def sample(*a) = [:own, a]
  def pop(*a) = [:own, a]
  def shift(*a) = [:own, a]
end
def pick(*a) = a[ARGV.size]
def min(t, *a) = t.min(*a)
def max(t, *a, &b) = t.max(*a, &b)
def first(t, *a) = t.first(*a)
def last(t, *a) = t.last(*a)
def sample(t, *a) = t.sample(*a)
def pop(t, *a) = t.pop(*a)
def shift(t, *a) = t.shift(*a)

ary = pick([3, 4, 5], 1)
p min(ary), min(ary, 1), min(ary, 2)
p max(ary), max(ary, 2), max(ary, 1) { |a, b| b <=> a }
p first(ary), first(ary, 2), last(ary), last(ary, 2)
p sample(pick([7], 1)), sample(pick([7], 1), 1)
p pop(ary), pop(ary, 1), shift(ary), shift(ary, 1)
p first(pick(1..3, 1)), first(pick({ a: 1 }, 1)), first(pick({ a: 1 }, 1), 1)
begin
  first(ary, 1, 2)
rescue ArgumentError => e
  puts e.message
end
