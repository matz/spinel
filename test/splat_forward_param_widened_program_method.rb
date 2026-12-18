# A method's rest splatted into a call on a parameter one call site gives an
# Array and another an object of the program's from a method's answer: the
# object's own method (or its method_missing) takes the call whole.
def id(v) = v
class Ends
  def last(*a) = [:own_last, a]
end
def ls(o, *a) = o.last(*a)
p ls([3, 1, 2], 2)
p ls(id(Ends).new, 1, 2)
p ls(id(Ends.new), 1, 2, 3)
p ls([4, 5])
class Sized
  def method_missing(n, *a) = [:mm, n, a]
  private def first(*) = :private_first
end
def fs(o, *a) = o.first(*a)
p fs([3, 1, 2], 2)
p fs(id(Sized.new), 2)
begin
  p ls([1, 2], 1, 2)
rescue ArgumentError => e
  p e.message
end
