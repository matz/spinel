# `self.class[*list]` and `self.class[k: v]` in an Array or Hash subclass
# build one of the class, whatever the list's length.
class Opts < Hash
  def of(list) = self.class[*list]
  def pairs = self.class[x: 1, y: 2]
  def string_key = self.class["k" => 1]
  def merged(h) = self.class[**h, z: 3]
end
o = Opts.new
p o.of([1, 2, 3, 4]), o.of([[[1, 2]]]), o.of([]), o.of([{ a: 1 }])
p o.of([1, 2]).class
begin
  o.of([1, 2, 3])
rescue ArgumentError => e
  puts e.message
end
p o.pairs, o.pairs.class, o.string_key, o.merged({ q: 1 })

class List < Array
  def copy = self.class[*self]
  def wrap = self.class[0, *map { |x| x * 2 }, 9]
  def join_two(a, b) = self.class[*a, *b]
  def copies(n) = n.times.map { |i| self.class[*self, i] }
end
l = List[1, 2, 3, 4, 5]
p l.copy, l.copy.class, l.wrap, l.join_two([1], ["x", :y]), l.copies(2)

# with a subclass, the class is the run time's
class Base < Hash
  def mk(v) = self.class[x: v]
end
class Derived < Base
end
p Base.new.mk(1), Derived.new.mk(2), Derived.new.mk(2).class

# a class with no `[]`
class Plain
  def splat(l) = self.class[*l]
  def keys = self.class[a: 1]
end
begin
  Plain.new.splat([1])
rescue NoMethodError => e
  puts e.message
end
begin
  Plain.new.keys
rescue NoMethodError => e
  puts e.message
end
