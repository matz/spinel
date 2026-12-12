# A callable handed with & to sort_by, sum or map, on a value that may be
# an Array or an object of a class with an each of its own, answers what
# the call answers, and a nil callable gives the blockless form.
class A
  include Enumerable
  def each
    yield 5
    yield 4
  end
end
class B
  def each = 1
end
def pick(i) = i == 0 ? [3, 1, 2] : (i == 1 ? A.new : B.new)
def run(x, b) = x.sort_by(&b)
def tot(x, b) = x.sum(&b)
def mp(x, b) = x.map(&b)
def nb(i) = i == 0 ? nil : ->(v) { -v }
p run(pick(0), ->(v) { -v })
p run(pick(1), ->(v) { -v })
p tot(pick(0), ->(v) { v * 2 })
p tot(pick(1), ->(v) { v * 2 })
p mp(pick(0), ->(v) { v + 1 })
p mp(pick(1), ->(v) { v + 1 })
p run(pick(0), nb(1))
p run(pick(0), nb(0)).class
p mp(pick(1), nb(0)).class
begin
  run(pick(2), ->(v) { v })
rescue NoMethodError => e
  p e.message[0, 30]
end
