# any?/all?/one?/none? spread from a rest (`r.none?(*a)`, a public_send
# forwarding `*args`) on a receiver that is an Array or a Hash, or an object
# of a class with its own method of the name, answer the builtin's predicate
# for the Array and the Hash.
class Picky
  def none?(*) = :picky
  def any?(*) = :picky
end

def none_of(r, *a) = r.none?(*a)
def any_of(r, *a) = r.any?(*a)
def fwd(r, n, *a) = r.public_send(n, *a)

h = [{ a: 1 }, Picky.new][ARGV.size]
l = [[1, :x], Picky.new][ARGV.size]
p none_of(h), none_of(h, Array), none_of(h, Integer)
p none_of(l), none_of(l, Symbol), any_of(l, String)
p fwd(h, :none?), fwd(h, :any?, Array), fwd(l, :none?, Float)
p none_of(Picky.new), any_of(Picky.new, 1)
