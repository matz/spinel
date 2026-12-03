# combination, permutation and their repeated forms with a block over a
# String, Symbol or other typed Array: as a statement and as a value.
["a", "b"].combination(1) { |c| p c }
["a", "b"].permutation { |c| p c }
[:a, :b].repeated_combination(2) { |c| p c }
[:a, :b].repeated_permutation(2) { |c| p c.map(&:to_s).join }
words = %w[x y z]
out = []
words.combination(2) { |pair| out << pair.join("-") }
p out
def g = %w[p q].permutation(2) { }
p g
pr = proc { [:m, :n].repeated_combination(1) { |c| c } }
p pr.call
def f = yield
p f { %w[a b].combination(2) { } }
x = %w[k l].repeated_permutation(1) { |c| print c.first }
puts
p x

%w[ab cd ef].combination(2) { |a, b| p a.upcase + b }
%w[ab cd].permutation(2) { |c| p c.first.upcase }
[[1, 2], [3]].combination(1) { |c| p c }
[[1, 2], [3]].permutation { |c| p c.flatten.sum }
class Pt
  attr_reader :v
  def initialize(v) = @v = v
end
[Pt.new(1), Pt.new(2), Pt.new(3)].combination(2) { |c| p c.sum(&:v) }
[{a: 1}, {b: 2}].repeated_permutation(2) { |c| p c.size }
[1.5, 2.5].combination(1) { |c| p c }
p %w[a b c].combination(2).to_a.size
e = %w[a b].permutation
p e.next
cnt = 0
%w[a b c d].repeated_combination(3) { cnt += 1 }
p cnt
syms = %i[x y]
r = syms.permutation(2) { |s| print s.join(",") + " " }
puts
p r.equal?(syms)
