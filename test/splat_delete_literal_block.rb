# x.delete(*a) { } with a block written out: Array's and Hash's delete run it
# where there is nothing to delete, also beside a class with its own delete.
class Own
  def delete(*a, &b) = [:own, a, b ? b.call(0) : :none]
end
class Two
  def delete(a, b = :d) = [:two, a, b, yield(9)]
end

def del(x, *a) = x.delete(*a) { :lit }
def list(x, a) = x.delete(*a) { |k| [:no, k] }
def lead(x, a) = x.delete(1, *a) { |k| [:no, k] }

p del([1, 2, 1], 1), del([1, 2, 1], 5), del({ 1 => 2 }, 1), del({ 1 => 2 }, 5)
p list([1, 2, 1], [5]), list({ a: 1 }, [:b]), list({ a: 1 }, [:a]), list("aab", ["a"])
p lead([1, 2], []), lead([2], []), lead({ 1 => 3 }, [])
p list(Own.new, []), list(Own.new, [1]), list(Own.new, [1, 2, 3]), lead(Own.new, [2])
p list(Two.new, [1]), list(Two.new, [1, 2]), lead(Two.new, [2])

# the receiver is changed, and the block sees and sets the locals around it
def seen(x, a)
  n = 0
  r = x.delete(*a) do |k|
    n += 1
    m = [k].map { |v| [v, n] }
    m
  end
  [r, n, x.is_a?(Own) ? nil : x]
end
p seen([3, 4], [3]), seen([3, 4], [5]), seen({ 3 => 4 }, [5]), seen(Own.new, [1, 2])

def brk(x, a)
  r = x.delete(*a) { break :broke }
  [:after, r]
end
def nxt(x, a) = x.delete(*a) { |k| next :nxt if k; :never }
def ret(x, a)
  x.delete(*a) { return :ret }
  :kept
end
[[7], { 7 => 8 }].each { |x| p brk(x.dup, [1]), brk(x.dup, [7]), nxt(x.dup, [1]), ret(x.dup, [1]), ret(x.dup, [7]) }
p brk(Own.new, [1]), ret(Own.new, [1, 2])

# the receiver and the list run once
$log = []
def recv = ($log << :recv; [1, 2])
def once(a) = recv.delete(*a) { $log << :block; :lit }
p once([9]), once([1]), $log
p list(Own.new, (1..10).to_a)
