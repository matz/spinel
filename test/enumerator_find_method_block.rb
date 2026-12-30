# A bound Method as the block of an Enumerator's find, detect and take_while.
def two?(x) = x == 2
def pair?(x) = x == [5, 1]
def both(a, b) = b == 1
e = [1, 2, 3].each
meth = method(:two?)
p e.find(&meth), e.detect(&2.method(:==)), e.take_while(&1.method(:==))
p e.find(-> { :none }, &9.method(:==))
p [4, 5].each_with_index.find(&method(:pair?))
begin
  p [4, 5].each_with_index.find(&method(:both))
rescue ArgumentError => x
  puts x.message
end
class Finder
  def big(x) = x > 1
  def run(e, *a) = e.find(*a, &method(:big))
end
p Finder.new.run([1, 2].each)
