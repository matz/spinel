# A held chain with an each_with_object or a with_index { }, in a program whose own class has a `lazy`.
class Feed
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def lazy = [7, 8]
end
p Feed.new.lazy.each_with_object([]).with_index.to_a
log = []
r = [1, 2].lazy.map { |x| log << x; x }.each_with_object([]).with_index
p r.class, log
q = [3, 4].lazy.map { |x| log << x; x }
p q.class, log, q.first(1)
p (1..4).lazy.each_slice(2).with_index { |s, i| p [s, i] }.first(1)
