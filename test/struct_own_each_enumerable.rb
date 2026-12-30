# Enumerable's methods on a Struct whose each the program writes walk that each; Struct's own to_a, to_h, select and
# filter read the members.
class W < Struct.new(:a, :b)
  def each
    return to_enum(:each) unless block_given?
    yield 7; yield 8; yield 9
    self
  end
end
module Walk
  def each = (yield 4; yield 6; self)
end
S = Struct.new(:a, :b) { include Walk }
class Kid < W; end
class Sup < Struct.new(:a, :b)
  def each(&b) = (puts "sup"; super)
end
class Pairs < Struct.new(:a, :sum)
  include Enumerable
  def each = (yield 1, 2; yield 3, 4)
end
class Own
  include Enumerable
  def each = (yield 1; yield 2; self)
end
Plain = Struct.new(:a, :b)
def b(x) = [x, 1][0]
def try = (yield rescue "#{$!.class}")
def all(x)
  p try { x.map { |v| v } }, try { x.sort_by { |v| -v } }, try { x.count }, try { x.entries }, try { x.first }, try { x.first(2) }
  p try { x.sum { |v| v } }, try { x.min }, try { x.max(2) }, try { x.include?(8) }, try { x.reduce(:+) }, try { x.inject { |q, r| q + r } }
  p try { x.each_slice(2).to_a }, try { x.each_cons(2).to_a }, try { x.each_with_index.to_a }, try { x.each_entry.to_a }
  p try { x.each_with_index.map { |v, i| [v, i] } }, try { x.each_with_object([]) { |v, m| m << v } }, try { x.reverse_each.to_a }
  p try { x.select { |v| v } }, try { x.filter { |v| v } }, try { x.find_all { |v| v } }, try { x.reject { |v| v == 1 } }, try { x.filter_map { |v| v } }
  p try { x.partition { |v| v == 7 } }, try { x.group_by { |v| v } }, try { x.tally }, try { x.zip([1, 2]) }, try { x.to_set }
  p try { x.drop(1) }, try { x.take(1) }, try { x.find { |v| v } }, try { x.find_index(8) }, try { x.each_slice(2) { |v| p v } == x }
  p try { x.to_a }, try { [*x] }, try { x.take_while { |v| v } }, try { x.chunk_while { |q, r| r == q + 1 }.to_a }
  p try { x.flat_map { |v| [v, v] } }, try { x.min_by { |v| v } }, try { x.uniq }, try { x.sort }, try { x.minmax }, try { x.cycle(2).to_a }
  p try { x.any? { |v| v == 8 } }, try { x.all?(Integer) }, try { x.none? }, try { x.each_with_index { |v, i| p [v, i] } == x }
  for v in x do p v end
end
VALS = [W.new(1, 2), S.new(1, 2), Kid.new(1, 2), Own.new, Plain.new(1, 2), Sup.new(1, 2)]
VALS.each { |v| all(v) }
p VALS[0].lazy.map { |v| v + 1 }.first(2)
w = W.new(1, 2)
p w.map { |v| v + 1 }, w.sort_by { |v| -v }, w.select { |v| v.odd? }, w.filter(&:odd?), w.find_all { |v| v.odd? }, w.sum, w.entries
p w.each_with_index.to_a, w.each_slice(2).to_a, w.inject { |q, r| q * r }, w.include?(8), w.to_set, w.to_a, w.to_h, w.count
p w.each_with_index { |v, i| p [v, i] } == w
for v in w do p v end
q = Pairs.new(5, 6)
p q.map { |x, y| [x, y] }, q.to_a, q.sum, q.each_with_index.to_a, q.count, q.select { |x| x }, q.entries
p b(q).map { |x, y| [x, y] }, b(q).sum, b(q).count, b(q).each_with_object([]) { |v, m| m << v }, b(q).first
s = Sup.new(1, 2)
p s.map { |v| v }, s.sum, b(s).map { |v| v }
