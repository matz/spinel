# An object splatted to a builtin is converted by its to_a once, however many counts the call is tried with
class Conv
  def initialize(*a) = (@a = a; @n = 0)
  def to_a
    @n += 1
    puts "to_a #{@n}"
    @a + [@n]
  end
end
class Own
  def slice(*a) = [:slice, a]
  def first(n = 0) = [:first, n]
  def take(*a) = [:take, a]
end
def try
  p yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
def sl(e, a) = e.slice(*a)
def sl2(e, a) = e.slice(*a.itself)
def fi(e, a) = e.first(*a)
def tk(e, a)
  e.take(*a)
end
def sl3(e, x, a) = e.slice(x, *a)
def blk(e, a) = [0].map { e.slice(*a) }
def w(e, a)
  b = a
  e.slice(*b)
end
c = ->(*a) { ARGV.empty? ? Conv.new(*a) : 3 }
try { sl(Own.new, c.()) }
try { sl([1, 2, 3], c.()) }
try { sl([1, 2, 3], c.(0)) }
try { sl2(Own.new, c.()) }
try { sl2([1, 2, 3], c.()) }
try { fi(Own.new, c.()) }
try { fi([1, 2], c.()) }
try { fi([1, 2], c.(1, 2)) }
try { tk(Own.new, c.()) }
try { tk([1, 2], c.()) }
try { sl3(Own.new, 1, c.()) }
try { sl3([1, 2], 0, c.()) }
try { blk(Own.new, c.()) }
try { w(Own.new, c.()) }
try { sl(Own.new, [1]) }
try { sl([4, 5], 1) }
