# A computed send whose splat is a written list, ahead of a block argument: the
# list's values are the call's arguments, whatever the receiver.
class Own
  def map(*a, &b) = [:own, a, b&.call(1)]
  def detect(*a, **k, &b) = [:detect, a, k, b ? b.call(2) : nil]
end
def lit(r, n, m, pr) = r.send(*[n], m, &pr)
def two(r, n, pr) = r.send(*[n, 1], &pr)
def nil_first(r, n, *e) = r.send(n, nil, *e) { |x| x == 2 }
pr = proc { |x| [x] }
p lit(Own.new, :map, 1, pr), lit(Own.new, :map, 1, nil)
p two(Own.new, :map, pr), two([4, 5], :first, nil)
p nil_first(Own.new, %i[detect find][ARGV.size]), nil_first([1, 2, 3], %i[detect find][ARGV.size])
