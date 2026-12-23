class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = @o.respond_to?(m, p)
end
def f(w)
  n = 0
  w.each { |x| w.each { |y| n += 1 } }
  n
end
p f(W.new([3, 4]))
