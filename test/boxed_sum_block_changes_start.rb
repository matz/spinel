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
