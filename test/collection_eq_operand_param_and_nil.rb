# The == (or <=>) an Array or Hash asks takes the collection, whatever else the
# program passes it, and two slots that both hold nil are equal.
class A
  attr_reader :n
  def initialize = @n = 1
  def to_ary = [1]
  def ==(o) = o.n == n
end
p A.new == A.new
begin
  p [1] == A.new
rescue NoMethodError => e
  puts e.message
end
class H
  attr_reader :n
  def initialize = @n = 1
  def to_hash = {a: 1}
  def ==(o) = o.n == n
end
p H.new == H.new
begin
  p({a: 1} == H.new)
rescue NoMethodError => e
  puts e.message
end
class C
  include Comparable
  attr_reader :n
  def initialize = @n = 1
  def to_ary = [1]
  def <=>(o) = o.is_a?(C) ? n <=> o.n : (o.size == 1 ? 0 : nil)
end
class D < C
  def ==(o) = o.class == Array
end
p C.new == C.new
p [1] == C.new
p [1, 2] == C.new
p [1] == D.new
class Q
  def ==(o) = true
end
class Box
  attr_accessor :a, :q
  def same = @a == @q
  def diff = @a != @q
  def back = @q == @a
end
b = Box.new
puts b.same, b.diff, b.back
b.a = [1]
puts b.same, b.diff, b.back
b.q = Q.new
puts b.same, b.diff, b.back
class Hidden
  def to_ary = [1]
  private :to_ary
  def ==(o) = false
end
class Slots
  attr_accessor :a, :h
  def same = @a == @h
  def diff = @a != @h
end
s = Slots.new
puts s.same, s.diff
s.a = [1]
puts s.same, s.diff
s.h = Hidden.new
puts s.same, s.diff
s.a = nil
puts s.same, s.diff
