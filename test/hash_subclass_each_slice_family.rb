# Enumerable's walks in a Hash subclass, called on self and through super:
# each_slice, each_cons, each_entry, a seeded inject, each_with_index handed a block.
class G < Hash
  def slices(n) = each_slice(n)
  def conses(n) = self.each_cons(n)
  def entries_of = each_entry
  def slices_do(n)
    a = []
    r = each_slice(n) { |x| a << x }
    [a, r.class]
  end
  def total(from, &b) = inject(from, &b)
  def indexed(&b) = each_with_index(&b)
end
g = G.new
g[:a] = 1
g[:b] = 2
g[:c] = 3
p g.slices(2), g.slices(2).to_a, g.slices(2).size
p g.conses(2), g.conses(2).to_a
p g.entries_of, g.entries_of.to_a
p g.slices_do(2)
p g.total(10) { |s, (k, v)| s + v }
p g.indexed { |(k, v), i| p [k, v, i] }.class
p g.each_slice(2), g.each_cons(2), g.each_entry

class S < Hash
  def each_slice(n) = super
  def each_cons(n, &b) = super(n, &b)
  def each_entry = super
  def inject(a) = super
  def reduce(a, &b) = super(a, &b)
  def each_with_index(*a, &b) = super(*a, &b)
end
s = S.new
s[:x] = 1
s[:y] = 2
a = []
p s.each_slice(1) { |x| a << x }.class, s.each_cons(2) { |x| a << x }.class, s.each_entry { |x| a << x }.class, a
p s.each_slice(2), s.each_cons(1).to_a, s.each_entry.to_a
p s.inject(0) { |t, (k, v)| t + v }, s.reduce(5) { |t, (k, v)| t * v }
p s.each_with_index { |(k, v), i| p [k, v, i] }.class
begin
  s.each_slice(0) { }
rescue ArgumentError => e
  p e.message
end

# a to_a of the class's own is not what the walk reads
class T < Hash
  def to_a = [9]
  def t = each_slice(1).to_a
end
t = T.new
t[:a] = 1
p t.t


# a blockless walk reads the object as it is walked
w = G.new
w[:p] = 1
walks = [w.entries_of, w.slices(1), w.each_entry]
w[:q] = 2
walks.each { |x| p x.to_a }
