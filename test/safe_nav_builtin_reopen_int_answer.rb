class Hash
  def a = 1
end
class Array
  def a = size
  def b = 0
  def s = "x#{size}"
end
class String
  def n = length
end
h = {b: 1}
x = h&.a
p x
y = [1]
p(y.frozen? ? y&.a : y&.b)
z = ARGV.size > 5 ? [1, 2] : nil
p z&.a
p z&.s
w = ARGV.size > 5 ? nil : [3, 4, 5]
p w&.a
p w&.s
s = ARGV.size > 5 ? nil : "abc"
p s&.n
hh = ARGV.size > 5 ? nil : { k: 1 }
p hh&.a
