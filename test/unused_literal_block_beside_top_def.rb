# A call with a block its method never runs goes to the receiver's method, not
# to a top-level def of the name.
def flags = "top"
public :flags
def hey(x = 1) = "top#{x}"
class Base
  def pr = proc { hey(5) { |*| break 9 } }
end
class Ints < Base
  def flags = [1, 2]
  def hey(x = 2) = "sub#{x}"
end
#: (Base?) -> void
def go(x)
  p x&.flags { |*| break 9 }
end
go(Ints.new)
p Ints.new.pr.call
o = self
def self.greet = "hi"
p o.greet { |*| break 9 }
def helper2 = puts("h")
Object.new.send(:helper2) { |*| break 9 }
