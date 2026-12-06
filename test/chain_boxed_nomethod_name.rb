# chain on a value of more than one class: a receiver with no elements
# raises the NoMethodError of chain, and an argument with none that of the
# each the chain's walk calls, nil included (whose to_a answers []).
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
def ch(t) = t.chain([1]).to_a
def ca(t, u) = t.chain(u).to_a
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
[[2], "ab", 1..2, { a: 1 }, nil, 3, :s, Bag.new(7, 8), [1].each].each do |v|
  show { ch(v) }
  show { ca([0], v) }
end
p ([1, 2].each + [3].each).to_a
s = "ab"
show { s.chain.to_a }
