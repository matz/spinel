# A Hash held in a value that may hold another type: each_value.with_index
# hands each value boxed, and the block's `<<` mutates the stored String.
x = { k: +"a", j: +"b" }
x = "s" if ARGV.size > 99
x.each_value.with_index { |q, i| q << "!" * (i + 1) }
p x

x.each_value.with_index(10) { |q, i| q << i.to_s }
p x

class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("x") if ARGV.size > 99
s = +"a"
Box.new({ k: s }).v.each_value.with_index { |q, i| q << "!" }
p s
