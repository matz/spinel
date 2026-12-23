class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(*) = true
end
w = W.new([1, 2, 3])
s = 0
w.each { |x| s += w.size; w.each { |y| s += w.first + x * y; w.map { |z| s += w.last } } }
p s
t = W.new({a: 1})
n = 0
t.each { |k, v| t.each_key { |k2| t.each_value { |v2| n += t.size + v + v2 } } }
p n
u = W.new("abc")
r = []
u.each_char { |c| u.each_char { |d| r << u.length + (c + d).size } }
p r.sum
