# A held Lazy with with_index, each_with_index and the stages that change or drop
# elements: nothing runs until the chain is forced.
def idx(l) = l.with_index(1) { |x, i| p [x, i] }
def ewi(l) = l.each_with_index
l = [5, 6, 7].lazy
p l
r = idx(l)
p r.first(1), r.to_a, r.size, r
p ewi(l).map { |x, i| x * i }.to_a, ewi(l).select { |x, i| i > 0 }.first(1), ewi(l)
p idx(l.map { |x| x + 1 }).to_a
def eager(l) = l.each_with_index { |x, i| p [x, i] }
p eager(l), eager(l.map { |x| x + 1 })
p ewi((1..).lazy).map { |x, i| x * i }.first(3)
class Many
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    self
  end
end
m = Many.new.lazy
p ewi(m).to_a, idx(m).map { |a, b| [a, b] }.to_a
p ewi(ewi(l)).to_a
