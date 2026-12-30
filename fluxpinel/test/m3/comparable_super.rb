# A <=> that asks == of the same two objects again, by == or by a super
# that reaches Object#<=>: Comparable#== ends at the outermost call of the
# pair, with false (the versions of Bundler compare so).
class Spec
  include Comparable
  attr_reader :sort_obj
  def initialize(n) = @sort_obj = [n]
  def <=>(other)
    if other.respond_to?(:sort_obj)
      sort_obj <=> other.sort_obj
    else
      super
    end
  end
end
p((Spec.new(1) <=> 1), Spec.new(1) == 1, Spec.new(1) != 1, Spec.new(1) == Spec.new(1), Spec.new(1) < Spec.new(2))

class Only
  include Comparable
  def <=>(other) = super
end
a = Only.new
p((a <=> 1), a == 1, (a <=> a), a == a, a == Only.new)

class Asks
  include Comparable
  def <=>(other)
    return 0 if self == other
    1
  ensure
    $ensured = ($ensured || 0) + 1
  end
end
p Asks.new == Asks.new, $ensured

# without Comparable, == is the identity
class Plain
  def <=>(other) = super
end
b = Plain.new
p((b <=> 3), (b <=> b), b == 3)

# nested comparisons of other pairs are no recursion
class Node
  include Comparable
  attr_reader :n, :child
  def initialize(n, child = nil) = (@n = n; @child = child)
  def <=>(other) = child ? (child == other.child ? 0 : 1) : n <=> other.n
end
def chain(depth, n) = depth.times.inject(Node.new(n)) { |c, _| Node.new(0, c) }
p chain(50, 1) == chain(50, 1), chain(50, 1) == chain(50, 2)

def found
  [3, 1].each { |i| return i unless Asks.new == i }
end
p found
p catch(:done) { 3.times { throw :done, :ok unless Asks.new == 1 } }
p [1, 2].map { |n| break n unless Only.new == n }
p Only.new.method(:==).call(2)
