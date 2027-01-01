# What a held Lazy's chunk and slice_before ask of each value, and when.
def ok_then(l, k) = l.chunk { |x| x == 1 ? :ok : k }
def before(l, pat) = l.slice_before(pat)
l = [1, 2].lazy
[:_bad, :_alone, :_separator, nil, :fine].each do |k|
  p ok_then(l, k).first(1)
rescue RuntimeError => e
  puts e.message
end
p ok_then(l, :_alone).to_a, ok_then(l, :_separator).to_a

n = 0
asked = []
pat = ->(x) { asked << x; n += 1; n.even? }
c = before([1, 2, 3].lazy, pat)
p c.to_a, asked
asked.clear
n = 1
p c.to_a, asked
asked.clear
p c.first(1), asked

# a pattern with a === of its own
class Every
  def initialize(n) = (@n = n; @i = 0)
  def ===(x)
    puts "asked #{x}"
    (@i += 1) % @n == 0
  end
end
p before([1, 2, 3].lazy, Every.new(2)).to_a
