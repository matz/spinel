# spinel: int64
# A define_singleton_method that replaces the module method it stands in,
# where the method's own value and the block's differ in representation: a
# nilable Integer, a Bignum beside an Integer, Procs of different results,
# nil beside an Integer, and a block that answers nil. The first call answers
# the method's value, later calls the block's. The block's method answers
# the name it was defined under to __method__, and on a frozen class the
# method raises FrozenError before defining anything.
module Nilable
  def nilable
    flag = ARGV.empty?
    define_singleton_method(:nilable) { flag ? nil : 2 }
    1
  end
end
module Big
  def big
    x = 1
    define_singleton_method(:big) { x }
    18446744073709551616
  end
end
module Procs
  def pr
    f = -> { 42 }
    define_singleton_method(:pr) { f }
    -> { "first" }
  end
end
module NilTail
  def tail
    x = 1
    define_singleton_method(:tail) { x }
    nil
  end
end
module NilBlock
  def count
    x = 0
    define_singleton_method(:count) { x += 1; nil }
    x
  end
end
module Named
  def named
    x = 1
    define_singleton_method(:named) { [x, __method__] }
    [x, __method__]
  end
end
class A
  extend Nilable, Big, Procs, NilTail, NilBlock, Named
  def self.run = pr.call
end
p A.nilable, A.nilable
p A.big, A.big
p A.run, A.run
p A.tail, A.tail
p A.count, A.count
p A.named, A.named
class F; extend Named; end
F.freeze
begin
  F.named
rescue FrozenError => e
  p e.message, e.receiver
end
