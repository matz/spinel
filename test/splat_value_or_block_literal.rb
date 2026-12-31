# x.count(*a) { } and x.index(*a) { } with a block written out, on an Array or a
# Hash beside a class of the program's with its own count and index: the empty
# list is the block's form, one element the value's.
class Own
  def count(*a, &b) = [:count, a, b ? b.call(1) : :none]
  def index(a = :d, &b) = [:index, a, b.call(2)]
  def find_index(*a) = [:find_index, a, yield(3)]
  def rindex(*a) = [:rindex, a]
end
def try(l)
  r = begin; yield; rescue StandardError => e; e.class; end
  puts "#{l} #{r.inspect}"
end
def cnt(x, a) = x.count(*a) { |v| v == 1 }
def idx(x, a) = x.index(*a) { |v| v == 2 }
def fidx(x, a) = x.find_index(*a) { |v| v == 2 }
def ridx(x, a) = x.rindex(*a) { |v| v == 1 }
def rest(x, *a) = x.count(*a) { |v| v == 1 }

own = Own.new
arr = [1, 2, 1]
try("own") { [cnt(own, []), cnt(own, [5]), cnt(own, [5, 6, 7]), rest(own), rest(own, 1, 2)] }
try("own index") { [idx(own, []), idx(own, [5]), fidx(own, []), fidx(own, [1, 2]), ridx(own, []), ridx(own, [1, 2])] }
try("array") { [cnt(arr, []), rest(arr), idx(arr, []), fidx(arr, []), ridx(arr, [])] }
try("hash") { [cnt({ 1 => 2 }, []), rest({ 1 => 2 }), fidx({ 1 => 2 }, [])] }
try("typed") { a = []; [[1, 1].count(*a) { |v| v == 1 }, ["a", "b"].index(*a) { |v| v == "b" }] }

# the block sees and sets the locals around it, and may leave the method
def seen(x, a)
  n = 0
  r = x.count(*a) { |v| n += 1; [v].any? { |w| w == 1 } }
  [r, n]
end
p seen(arr, []), seen(own, [4])
def brk(x, a)
  r = x.count(*a) { break :broke }
  [:after, r]
end
def nxt(x, a) = x.count(*a) { |v| next true if v; false }
def ret(x, a)
  x.count(*a) { return :ret }
  :kept
end
[arr, own].each { |x| p brk(x, []), nxt(x, []), ret(x, []) }

# the receiver and the list run once
$log = []
def recv = ($log << :recv; [1, 2])
def once(a) = recv.count(*a) { |v| $log << v; v == 1 }
p once([]), $log
p cnt(own, (1..10).to_a)
