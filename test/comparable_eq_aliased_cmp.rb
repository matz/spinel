# A `<=>` that is an alias of a method asking == again: the program has no
# method written as `<=>`, so the comparison's helper is known only by what
# each class's `<=>` resolves to. (In a file of its own: another class's
# plain `<=>` asking == would emit the helper for this one too.)
class AliasedCmp
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def order(o)
    return 0 if self == o
    n <=> o.n
  end
  alias <=> order
end
a = AliasedCmp.new(1)
p a == a, a == AliasedCmp.new(1), a != AliasedCmp.new(1)
p a < AliasedCmp.new(2), [AliasedCmp.new(2), a].min.n
