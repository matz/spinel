# __send__ of minmax, sort and count through a forwarder over an Array, a
# Range and a String, beside a class of the program's own minmax: the
# Array's minmax answers its pair where the call is held boxed
def fwd_kw(t, m, *a, **kw, &b) = t.__send__(m, *a, **kw, &b)
def pick(n) = n == 0 ? [3, 1, 2] : n == 1 ? (1..4) : "hello"
3.times do |i|
  x = pick(i)
  p((fwd_kw(x, :sort) { |p, q| q <=> p } rescue :err))
  p((fwd_kw(x, :minmax) rescue :err))
  p((fwd_kw(x, :count, i == 2 ? "l" : 2) rescue :err))
end
class A
  def inspect = "#<A>"
  def minmax = :own
end
p fwd_kw(A.new, :minmax)
