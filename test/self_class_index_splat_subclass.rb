# `self.class[*list]` in an Array or Hash subclass with a subclass builds one
# of the receiver's class, whatever the list's length.
class Rows < Array
  attr_reader :tag
  def initialize(*)
    super
    @tag = 1
  end
  def copy = self.class[*self]
  def wrap = self.class[0, *map { |x| x * 2 }, 9]
  def join_two(a, b) = self.class[*a, *b]
  def of(v) = self.class[*v]
end
class Sorted < Rows
end
s = Sorted[3, 1, 2]
p s.copy, s.copy.class, s.wrap, s.join_two([1], ["x", :y]), s.join_two([], []).class
p s.of(1..5), s.of(nil), s.of(7), Rows[4, 5, 6].wrap.class
p Sorted.new.tag, Sorted.new.copy.tag

class Opts < Hash
  def of(list) = self.class[*list]
  def join_two(a, b) = self.class[*a, *b]
end
class Strict < Opts
end
[Opts, Strict].each do |k|
  o = k.new
  p o.of([1, 2, 3, 4]), o.of([[[1, 2]]]), o.of([]), o.of([{ a: 1 }]), o.join_two([1], [2])
  p o.of([1, 2]).class
end
begin
  Strict.new.of([1, 2, 3])
rescue ArgumentError => e
  puts e.message
end
