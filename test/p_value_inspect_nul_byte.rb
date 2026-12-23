# p hands its value on, and prints by the byte count an inspect of the
# program answers, a NUL byte in it too, as p as a statement does.
class C
  def inspect = "a\0b"
end
p C.new
x = (p C.new)
p x.class
R = Struct.new(:inspect)
item = R.new("c\0d")
y = (ARGV.empty? ? (p item) : nil)
p y.class
z = p(C.new, item)
p z.size
