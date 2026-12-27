# The conversions a builtin makes of its arguments run the version of the
# method that stands at the call: one the class defines again answers from
# there on, for an object typed as its class, for one of a subclass, and for a
# boxed one.
class Conv
  def to_s = "one"
  def inspect = "I1"
  def to_str = "s1"
  def to_int = 1
  def to_ary = [1, 2]
  def to_a = [7]
end
class ConvSub < Conv; end

def show(x)
  puts x
  p x
  puts "-" + x
  p [10, 20, 30][x]
  p [x, 9].flatten
  p([0] + x)
  p [*x, 8]
  p "as1s2".include?(x)
end
def boxed(x) = show([x, 1][0])

a = Conv.new
b = ConvSub.new
puts a
p a
p [10, 20, 30][a]
p([0] + a)
p [*b, 8]
show(b)
boxed(a)

class Conv
  def to_s = "two"
  def inspect = "I2"
  def to_str = "s2"
  def to_int = 2
  def to_ary = [3, 4]
  def to_a = [8]
end
puts a
p a
p [10, 20, 30][a]
p([0] + a)
p [*b, 8]
show(b)
boxed(a)
