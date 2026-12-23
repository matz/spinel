class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("s") if ARGV.size > 99
p Box.new([].each { |z| z }).v
def f(v) = v
f("s") if ARGV.size > 99
p f([].each { |z| }), f([].each_with_index { |z, i| i }), f([].reverse_each { |z| z })
a = [].each { |z| z }
a << 3
p a, f([].each { |z| p z }).size
