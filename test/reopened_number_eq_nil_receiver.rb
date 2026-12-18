# A reopened Float#== or Integer#== called on a local that may be nil:
# nil runs its own ==, which answers whether the other side is nil, and
# another method nil lacks raises NoMethodError.
class Float
  def near(o) = (self - o).abs < 0.01
  def ==(o) = o.is_a?(Float) && (self - o).abs < 0.01
end
class Integer
  def ==(o) = o.is_a?(Integer) && (self - o).abs < 2
end
x = ARGV.empty? ? nil : 2.5
p x == 2.5
p x == nil
p((x.near(1.0) rescue $!.class))
y = ARGV.empty? ? 2.501 : nil
p y == 2.5
p y == nil
i = ARGV.empty? ? nil : 3
p i == 4
p i == nil
j = ARGV.empty? ? 3 : nil
p j == 4
p 1.5 == 1.505, 7 == 8
