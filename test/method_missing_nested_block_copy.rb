# A call with a literal block on a receiver that may reach method_missing,
# whose block holds another such call: the method_missing arm's copy of the
# block takes the inner call to its hook too, as CRuby's dispatch does.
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

def count(w, v)
  s = 0
  w.each { |x| v.each { |y| s += 1 } }
  s
end

def pairs(w, v)
  a = []
  w.each { |x| v.each { |y| a << [x, y] } }
  a
end

def total(w, v)
  w.sum { |x| v.sum { |y| x * y } }
end

p count(W.new([1, 2]), V.new([3, 4, 5]))
p count([1, 2, 3], [4])
p pairs(W.new([1, 2]), V.new([3]))
p pairs([6], [7, 8])
p total(W.new([1, 2]), V.new([10, 20]))
p total([3], [4])
