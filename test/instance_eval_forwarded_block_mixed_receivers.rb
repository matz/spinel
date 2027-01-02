# A block handed on to `o.instance_eval(&b)`, o an object of the program's or
# a builtin value: its self is either. It was typed as the program's class
# alone, so a method that takes `self.size` was refused ("nil written into a
# non-nullable Integer slot"), or an Array had no size.
class Pt
  def initialize(x) = @x = x
  def size = @x * 10
end
def label(n) = "h#{n}"
def ev(o, &b) = o.instance_eval(&b)
def ex(o, n, &b) = o.instance_exec(n, &b)

[Pt.new(3), [1, 2], "abc", { a: 1 }].each do |o|
  p ev(o) { label(self.size) }, ev(o) { label(size) }
  p ev(o) { x = size; x + 1 }, ex(o, 2) { |n| size * n }
  p ev(o) { [1, 2].map { |i| i + size } }
end
