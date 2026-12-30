# spinel: int64
# sum with a starting value and a block passed on: each answer is added before the block runs for the next element.
class Bag
  def sum(*r) = [:bag, r]
end
def go(t, *a, &b) = t.sum(*a, &b)
def try
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
seed = []
p go([1, 2], seed) { |x| seed << x; [x] }, seed
text = +"a"
p go(["b", "c"], text) { |x| text << "-"; x }, text
order = []
try { go([1, [2], 3], [0]) { |x| order << x; x } }
p order
list = [1, 2]
p go(list, []) { |x| list << 9 if list.size < 4; [x] }
p go([[1, 2], [3, 4]], []) { |a, b| [b, a] }, go(Bag.new, 1), go([1, 2], 10) { |x| x * 2 }
[1..2, "a".."b", { 1 => 2, 3 => 4 }, [1, 2].each, 1.step(5, 2), [5, 6].each_with_index].each do |t|
  start = []
  p go(t, start) { |x| start << x; [x] }
  p go(t, []) { |x, y| [y, x] }
end
# the first answer that cannot be added ends the walk
[[1, 2], 1..2, [1, 2].each].each do |t|
  # (CRuby 4.0.9 runs an Array's first block twice where the sum starts at a Float)
  (t.is_a?(Array) ? [0, nil] : [0, 0.5, nil]).each do |start|
    seen = []
    begin
      go(t, start) { |x| seen << x; nil }
    rescue TypeError, NoMethodError => e
      p seen, e.message
    end
  end
end
tenths = [0.1, 0.2, 0.3]
[0, 0.0, 1r].each { |start| p go(tenths, start) { |x| x }, go(tenths.each, start) { |x| x } }
p go([3, 0.1, 5r], 1) { |x| x }, go([1, 2**64], 1) { |x| x }, go([1e100, 1.0, -1e100].each, 0) { |x| x }
p go([5, 6].each_with_index, 0) { |x| x[1] }, go([], 3) { |x| x }, go([], 0.5) { |x| x }
