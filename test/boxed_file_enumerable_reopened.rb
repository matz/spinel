# A method of Enumerable's that the program defines on IO or File is the one
# a boxed File runs, beside a class whose each makes the dispatch necessary.
class Own
  include Enumerable
  def each
    yield 1
    yield 2
  end
end

class IO
  def each
    yield 4
    yield 6
  end
end

def total(v)
  sum = 0
  v.each { |x| sum += x }
  sum
end

p total([File.open(__FILE__), 1].first)
p total([Own.new, 1].first), total([[7, 8], 1].first)
