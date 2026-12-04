# first/last/take spread from a rest on a receiver that is an Array or a Hash, or an object of a class with its
# own method of the name, answer the builtin's for each count the list can have.
class Picky
  def first(*) = :picky
  def last(*) = :picky
  def take(*) = :picky
end
def first_of(r, *a) = r.first(*a)
def last_of(r, *a) = r.last(*a)
def take_of(r, *a) = r.take(*a)
l = [[1, 2, 3], Picky.new][ARGV.size]
p first_of(l), first_of(l, 2), last_of(l), last_of(l, 1), take_of(l, 2)
h = [{ a: 1, b: 2 }, Picky.new][ARGV.size]
p first_of(h), first_of(h, 1)
p first_of(Picky.new)
