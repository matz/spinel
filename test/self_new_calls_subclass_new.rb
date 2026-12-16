# A `new` inside a class's own `self.new` runs on self, which may be a
# subclass with a `self.new` of its own whose super reaches the class's:
# CRuby calls the subclass's. One that never reaches it, or a class with
# none below, keeps the call on the class's own.
class C
  def self.new(x)
    x.is_a?(Array) ? x.map { |i| new(i) } : [:c, x]
  end
end
class D < C
  def self.new(x)
    x.is_a?(Array) ? super(x) : [:d, x]
  end
end
class E < D; end
p D.new([1, 2])
p E.new([3])
p C.new([4])

class F
  def self.new(x)
    x.is_a?(Array) ? x.map { |i| new(i) } : [:f, x]
  end
end
class G < F
  def self.new(x) = [:g, x]
end
p F.new([5, 6]), G.new([7])
