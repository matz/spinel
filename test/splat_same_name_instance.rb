# A splat handed on by a method to a builtin of its own name, whose receiver is no object of its class
class A
  include Enumerable
  def each
    yield 3
    yield 1
    self
  end
end
class B
  include Enumerable
  def each
    yield 5
    yield 4
    self
  end
end
class T
  def sort(e, *a) = e.sort(*a)
  def to_a(e, *a) = e.to_a(*a)
  def minmax(e, *a) = e.minmax(*a)
  def first(e, *a) = e.first(*a)
  def min(e, *a) = e.min(*a)
  def sum(e, *a) = e.sum(*a)
  def include?(e, *a) = e.include?(*a)
  def each_slice(e, *a) = e.each_slice(*a).to_a
end
[A.new, B.new, [9, 8], {1 => 2}].each do |e|
  t = T.new
  p t.sort(e), t.to_a(e), t.minmax(e), t.first(e), t.first(e, 1), t.include?(e, 5), t.each_slice(e, 2)
end
[A.new, B.new, [9, 8]].each { |e| p T.new.min(e), T.new.min(e, 1), T.new.sum(e), T.new.sum(e, 2) }
