# A `for` over an object of an Array or Hash subclass calls the #each the subclass writes, as over any object.
class A < Array
  def each
    puts "own"
    yield 9
  end
end
def walk(x)
  for q in x do p q end
end
class Plain < Array; end
class Loud < Array
  def each(&b)
    puts "loud"
    super
  end
end
class H < Hash
  def each
    puts "own hash"
    yield [1, 2]
  end
end
class Holder
  def initialize = @a = A.new([5])
  def go
    for z in @a do p z end
    z
  end
end

a = A.new([3, 4])
r = for q in a do p q end
p q, r.equal?(a) || r
walk(a)
walk([1])
walk(Plain.new([2]))
for q in A.new([1]) do p q end
p Holder.new.go
for q in Loud.new([6, 7])
  next if q == 6
  p q
end
for q in Plain.new([8]) do p q end
h = H.new
h[:a] = 1
for k, v in h do p k, v end
for pair in h do p pair end
