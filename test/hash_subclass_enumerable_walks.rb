# Enumerable's methods that Hash has none of, on an object of a Hash subclass
class Table < Hash; end
p Table.new.merge!({ 1 => 2 }).each_entry.size
t = Table.new
t[1] = 2
t[3] = 4
p t.each_entry.to_a, t.each_slice(1).to_a, t.each_cons(2).size
t.each_entry { |x| p x }
r = t.each_slice(2) { |x| p x }
p r.class, r.equal?(t)
p t.each_cons(2) { |a, b| p a, b }.class
p t.slice_when { |a, b| true }.to_a, t.chunk_while { |a, b| true }.to_a
p t.zip([5, 6]), t.zip(t)
t.zip([5]) { |pair, n| p pair, n }
p Table.new.each_entry.size, Table.new.each_slice(2).to_a

# a method of the class's own stays the class's
class Own < Hash
  def each_entry(*a) = [:own, a]
  def each_slice(n) = [:slice, n]
end
o = Own.new
o[1] = 2
p o.each_entry, o.each_slice(2), o.each_cons(1).to_a

# ...and one with an each of its own by that each
class Rows < Hash
  def each
    yield [9, 10]
  end
end
class Loud < Hash
  def each(&b)
    puts "each"
    super
  end
end
def show(name) = puts("#{name}: #{yield.inspect}")
r = Rows.new
r[1] = 2
l = Loud.new
l[1] = 2
show("sort") { r.sort }
show("zip") { r.zip([5]) }
show("each_slice") { r.each_slice(1).to_a }
show("each_cons") { r.each_cons(1).to_a }
show("slice_when") { r.slice_when { |a, b| true }.to_a }
show("find_index") { r.find_index([9, 10]) }
show("each_entry") { r.each_entry { |q| p q }.size }
show("sort") { l.sort }
