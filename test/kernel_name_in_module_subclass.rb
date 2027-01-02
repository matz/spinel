# A module's method calls a Kernel function: the objects of a class that
# includes the module run Kernel's, those of a subclass with a method of that
# name run the subclass's.
module Label
  def label = format("%05d", 42)
  def count = Integer("4") + 1
  def shown = puts("shown")
  def each_label = [1, 2].map { |n| format("%d", n) }
end
module Outer
  include Label
  def outer = sprintf("%s", label)
end
class Tag
  include Outer
end
class Plain < Tag
end
class Own < Plain
  def format(a, b) = [a, b]
  def Integer(x) = 9
  def puts(x) = x.upcase
  def sprintf(a, b) = b
end
[Tag, Plain, Own].each do |k|
  t = k.new
  p t.label, t.count, t.shown, t.each_label, t.outer
end

# a class that only a computed name reaches
class Named < Tag
  def format(a, b) = :named
end
p Object.const_get(["Na", "med"].join).new.label
