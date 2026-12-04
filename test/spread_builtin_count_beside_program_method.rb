# A rest spread into a builtin's method (`r.first(*a)`) on a receiver that
# is an Array, a Hash or a String, or an object of a class with its own
# method of the name, answers the builtin's method for each count it is
# given, an element or an Array as the count says.
class Picky
  def first(*) = :picky
  def last(*) = :picky
  def take(*) = :picky
  def min(*) = :picky
  def include?(*) = :picky
  def center(*) = :picky
end

def first_of(r, *a) = r.first(*a)
def last_of(r, *a) = r.last(*a)
def take_of(r, *a) = r.take(*a)
def min_of(r, *a) = r.min(*a)
def inc_of(r, *a) = r.include?(*a)
def center_of(r, *a) = r.center(*a)

l = [[3, 1, 2], Picky.new][ARGV.size]
h = [{ a: 1, b: 2 }, Picky.new][ARGV.size]
s = ["ab", Picky.new][ARGV.size]
p first_of(l)
p first_of(l, 1)
p first_of(l, 2)
p last_of(l)
p last_of(l, 2)
p take_of(l, 2)
p min_of(l)
p min_of(l, 2)
p inc_of(l, 2)
p first_of(h)
p first_of(h, 1)
p center_of(s, 6)
p center_of(s, 6, "*")
p first_of(Picky.new, 1)
begin
  first_of(l, 1, 2)
rescue ArgumentError => e
  p e.message
end
begin
  first_of(l, "x")
rescue TypeError => e
  p e.message
end
begin
  first_of([5, Picky.new][ARGV.size], 1)
rescue NoMethodError => e
  p e.name
end
