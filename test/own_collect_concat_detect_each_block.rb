# A class's own collect_concat or detect, which Enumerable also names,
# with an each block on its answer: the class's method runs, chained or
# through a local, and an Enumerable class still takes the builtin's.
class C
  def collect_concat = [10, 20]
  def detect = [1, 2]
end
class D
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
p C.new.collect_concat.each { |x| x + 1 }
p C.new.detect.each { |x| x + 1 }
x = C.new.collect_concat
p x.each { |v| v * 2 }
y = C.new.detect
p y.each { |v| v }
p D.new.collect_concat.each { |v| [v, v] }
p D.new.detect.each { |v| v > 1 }
p [[1], [2]].collect_concat.each { |v| v }
