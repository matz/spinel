# Range#first checks the count at the next yield. Enumerable#take and
# a block's break stop at the yield that supplies the answer.
class Range
  def each
    p :first
    yield 9
    p :second
    yield 4
    raise "walked past the answer"
  end
end

r = 1..3
p r.first(1)
p r.take(0)
p r.take(1)
p(r.find { |i| i == 9 })
p(r.each_slice(1) { |s| break s })
p(r.each_cons(1) { |s| break s })
