# to_set handed a splat beside methods of the program's own of that name
require "set"
class A
  include Enumerable
  def each
    yield 3
    yield 1
    self
  end
end
class Own
  def to_set(*a) = [:own, a]
end
class One
  def to_set(a, b = 2) = [:one, a, b]
end
def conv(e, *a) = e.to_set(*a)
p conv(A.new), conv([2, 2]), conv({1 => 2}), conv(1..3), conv(Set[4]), conv([5].each)
p conv(Own.new), conv(Own.new, 1, 2), conv(One.new, 1), conv(One.new, 1, 3)
begin
  conv(5)
rescue NoMethodError => e
  puts e.message
end
a = [3, 3]
none = []
p a.to_set(*none), "ab".each_char.to_set(*none), A.new.to_set(*none) { |x| x + 1 }
x = nil
p x&.to_set(*none)
