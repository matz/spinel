# A splat handed to an iterator's name on a receiver that may be an Array or
# a class with a class method of that name: the class method takes the
# arguments, where Array's iterator would raise ArgumentError for them
class A
  def self.select(*a) = [:A, a]
end
def pick(r, *a) = r.select(*a)
p pick(A, 1)
p pick(A, 1, 2)
p pick(A)
p pick([1, 2, 3]).class
begin
  pick([1, 2, 3], 1)
rescue ArgumentError => e
  p e.message
end

# the same through a Method of it
def call_select(r, *a) = r.method(:select).call(*a)
p call_select(A, 3)
p call_select([4, 5]).class

# a program's instance method of the name beside an Array: the same
class Box
  def select(*a) = [:box, a]
end
p pick(Box.new, 1)
begin
  pick({ a: 1 }, 2)
rescue ArgumentError => e
  p e.message
end
