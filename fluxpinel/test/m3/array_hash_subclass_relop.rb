# Array has no <, <=, > or >= and Hash has them as subset tests, also on a subclass.
def t; yield; rescue Exception => e; "#{e.class}"; end
class AA < Array; end
p t { [1] < [2] }, t { [1] <= [2] }, t { [1] > [2] }, t { [1] >= [2] }, t { AA.new([1]) < AA.new([2]) }, t { AA.new([1]) >= [2] }, t { [1].between?(0, 3) }, t { [1].clamp([0], [3]) }
p t { [[2], [1]].sort }, t { [[2], [1]].max }, t { [AA.new([2]), AA.new([1])].sort.map(&:to_a) }, t { [AA.new([2]), [1]].min.to_a }
class HH < Hash; end
h = HH.new; h[1] = 2
p t { h < {1 => 2, 3 => 4} }, t { h <= h }, t { h > {} }, t { h >= {} }, t { h.between?(h, h) }, t { {a: 1} < {a: 1} }, t { [HH.new, h].sort }, t { [h, h].max }
p t { 1.0 < AA.new([1]) }, t { "a" < AA.new([1]) }, t { nil < 1 }, t { :a < "a" }
