# A splat call of a builtin name (first, last, take) that a program class
# also defines, even privately, on a receiver that may be an Array: the
# Array's call answers by the splat's length, and a length no builtin
# takes raises ArgumentError, and a forwarded &b is left unused. It
# raised NoMethodError for the Array.
class Sized
  def method_missing(n, *a) = [:mm, n, a]
  private def first(*) = :private_first
end
class Ends
  def last(*a) = [:own_last, a]
end

def sn(o, n, *a) = o.send(n, *a)
def fs(o, *a) = o.first(*a)
def ls(o, *a) = o.last(*a)
def lb(o, *a, &b) = o.last(*a, &b)

p sn([3, 1], :first, 1), sn([3, 1], :first), sn(Sized.new, :first, 1)
p fs([3, 1, 2]), fs([3, 1, 2], 2), fs(Sized.new, 2)
p ls([3, 1, 2]), ls([3, 1, 2], 2), ls(Ends.new, 1, 2)
p lb([3, 1, 2]), lb([3, 1, 2], 2) { 0 }, lb(Ends.new, 1)
begin
  fs([3, 1], 1, 2)
rescue ArgumentError => e
  p e.message
end
