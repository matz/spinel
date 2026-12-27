# A blockless permutation, combination or cycle(n) reads its Array when it is walked, not when it is made
n = [1, 2]
all = n.permutation
pairs = n.permutation(2)
comb = n.combination(2)
rperm = n.repeated_permutation(2)
rcomb = n.repeated_combination(2)
cyc = n.cycle(2)
n << 3
p all.to_a, all.size, all
p pairs.to_a, pairs.size, pairs
p comb.to_a, comb.size
p rperm.size, rperm.to_a.size
p rcomb.to_a, rcomb.size
p cyc.to_a, cyc.size, cyc
s = ["a", "b"]
e = s.combination(1)
s << "c"
p e.map(&:join), e.with_index.to_a
m = [1, "b", nil]
e = m.combination(2)
m.pop
p e.to_a, e.size
# (a run of next keeps the Array as it was when it began)
n = [1, 2, 3]
e = n.permutation(2)
p e.next, e.next
n << 4
p e.next, e.to_a.size, e.next
e.rewind
p e.next, e.size
# a boxed receiver, and an Array subclass
x = [1, [1, 2]][1]
e = x.permutation(2)
x << 3
p e.to_a.size, e
def pairs_of(a) = a.combination(2)
a = [1, 2, 3]
e = pairs_of(a)
a << 4
p e.to_a.size, pairs_of(["a", "b"]).to_a
class My < Array; end
b = My[1, 2]
e = b.permutation
b << 3
p e.to_a.size, e.size
p [].permutation.to_a, [1].cycle(-1).to_a, [1, 2].combination(5).to_a, [1, 2].permutation(0).to_a
begin
  [5, "q"][0].permutation(2)
rescue NoMethodError => err
  puts err.message
end
# (a size asked inside a walk leaves the walk alone, and an Array widened through another name is read as it is)
a = [1, 2, 3]
e = a.combination(2)
seen = []
e.each do |t|
  seen << t
  if seen.size == 1
    a << 4
    p e.size, e.to_a.size
  end
end
p seen
def add(x, v) = x << v
xs = [[1, 2], "s"]
e = xs[0].permutation(2)
add(xs[0], "x")
p e.size, e.to_a
class Item
  attr_reader :n
  def initialize(n) = @n = n
end
items = [Item.new(1), Item.new(2)]
e = items.combination(1)
items << Item.new(3)
p e.size, e.map { |t| t[0].n }

# a size is counted, not walked, and no tuple is made before a walk
a = [1]
e = a.repeated_permutation(30)
p e.next
a << 2
p e.size
p [1, 2].repeated_permutation(100).size, [*1..30].permutation.size, [*1..100].combination(50).size
p [1, 2].repeated_combination(3).size, [1, 2].combination(-1).size, [].repeated_permutation(2).size, [].permutation.size
# with_index pairs the tuples of the Array as it is when it is called
s = ["a", "b"]
e = s.combination(1)
s << "c"
p e.with_index.to_a, e.size
