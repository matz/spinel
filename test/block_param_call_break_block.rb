# A block parameter's call given a block with a break: the outer block's
# answer, a number, nil or a String, is the call's.
def y(&b) = b&.call(1) { |*| break 9 }
p y { |x| x > 1 ? 2 : nil }
p y { |x| x + 1 }
p y
def z(&b) = b.call(1.5) { |*| break 9 }
p z { |x| x * 2 }
def w(&b) = b&.call("a") { |*| break 9 }
p w { |x| x + "b" }, w
def v(&b)
  r = b&.call(2) { |q| break q }
  r
end
p v { |x| x * 1.5 }
define_method(:top) { |*a, &b| [a, b&.call { |*| break 9 }] }
p top(1, 2) { 3 }, top
