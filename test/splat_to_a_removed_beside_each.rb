# A class with an #each and no Enumerable has no other #to_a: once its own is removed, a splat asks its method_missing
# or wraps the object. Where Enumerable is in the chain, its #to_a stands below.
class Bare
  def each
    yield 1
    yield 2
  end
  def to_a = [9]
end
class Missing < Bare
  def to_a = [8]
  def method_missing(name, *args) = name == :to_a ? [41] : super
  def respond_to_missing?(name, all = false) = name == :to_a || super
end
class Mixed
  include Enumerable
  def each = yield(5)
  def to_a = [7]
end
module Walk
  include Enumerable
  def each = yield(3)
end
class Through
  include Walk
  def to_a = [6]
end
def show(x) = [*x].map { |e| e.is_a?(Integer) ? e : e.class }
all = [Bare.new, Missing.new, Mixed.new, Through.new]
p all.map { |x| show(x) }
class Missing
  remove_method :to_a
end
class Mixed
  remove_method :to_a
end
class Through
  remove_method :to_a
end
p all.map { |x| show(x) }
class Bare
  remove_method :to_a
end
p all.map { |x| show(x) }
p [*Bare.new].size, [*Missing.new], [*Through.new]
