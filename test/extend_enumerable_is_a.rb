# A class or module that extends Enumerable is an Enumerable, wherever the test is written.
class Three
  extend Enumerable
  def self.each
    yield 3
    yield 1
    self
  end
end
class Sub < Three; end
class Plain; end
module Walk
  include Enumerable
end
class Through
  extend Walk
  def self.each = yield(1)
end
module Single
  class << self
    include Enumerable
    def each = yield(1)
  end
end
class Late
  def self.each = yield(1)
end
Late.extend(Enumerable)
class Both
  extend Comparable
  extend Enumerable
  def self.each = yield(1)
end

p Enumerable === Three, Three.is_a?(Enumerable), Enumerable === Plain
[Three, Sub, Through, Single, Late, Both, Plain, Walk, Object, Sub.new, [1], 1, nil].each do |x|
  p [Enumerable === x, x.is_a?(Enumerable), Comparable === x]
end

def items(x)
  case x
  when Enumerable then x.to_a
  else x
  end
end
p items(Three), items([1]), items(Plain), items(2)
def walk?(x) = (x in Enumerable)
p walk?(Sub), walk?(Plain), walk?({})
