# A splat handed to a builtin's method beside a class's own of the name, which
# takes fewer of the counts: each count reaches the method the receiver has.
class Unused
  def inspect = "unused"
  def to_i = 0
end
def shown(a, *r)
  a.inspect(*r)
rescue ArgumentError => e
  e.message
end
p shown([1, nil]), shown({ a: 1 }), shown(1..2), shown("s"), shown(nil), shown(:q)
def hold(c) = c
p hold(:inspect.to_proc).call([1]), [[2], 3].map(&hold(:inspect.to_proc))
def int(a, *r)
  a.to_i(*r)
rescue ArgumentError => e
  e.message
end
p int("12"), int("ff", 16), int(3.7), int(nil)
# the class's own, and its own count
class Live
  def inspect = "live"
  def round(half = 0) = [:round, half]
  def first = :first
end
p shown(Live.new), shown(Live.new, 1)
def round(a, *r)
  a.round(*r)
rescue ArgumentError => e
  e.message
end
p round(Live.new), round(Live.new, 2), round(2.567), round(2.567, 1), round(7)
def first(a, *r)
  a.first(*r)
rescue ArgumentError => e
  e.message
end
p first(Live.new), first([1, 2]), first([1, 2], 1), first(Live.new, 1), first(1..3, 2)
