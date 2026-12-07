# A method_missing that forwards with a runtime-name send, called again
# inside the block it was handed (`w.each { w.size }`): the inner call's
# send was refused as a re-entry of the outer dispatch and compiled to
# "undefined method '__send__' for an instance of Array". It is reached
# through another call, so it is that call's own dispatch. A send an arm
# reaches through the same call again (the recursive visit) still stops.
class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(m, priv = false) = @o.respond_to?(m, priv)
end
class V
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.public_send(m, *a, &b)
  def respond_to_missing?(m, priv = false) = @o.respond_to?(m, priv)
end
class P
  def visit(w, n, &b) = n > 0 ? w.visit(w, n - 1, &b) : yield(n)
end

w = W.new([1, 2])
s = 0
w.each { |x| s += w.size }
p s
s = 0
w.each { |x| w.each { |y| s += x * y } }
p s
p w.map { |x| w.map { |y| [x, y] } }
s = 0
w.each { |x| w.each { |y| w.each { |z| s += x * y * z } } }
p s
v = V.new([3, 4])
p v.map { |x| v.sum + x }
W.new(P.new).then { |pw| pw.visit(pw, 3) { |n| p [:visited, n] } }
