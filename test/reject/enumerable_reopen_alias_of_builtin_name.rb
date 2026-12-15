# An alias, in a reopened Enumerable, of a method the body does not define
# has no def to copy for an Array: its call on one is refused. (CRuby
# prints [2], [2], [1] and [1].)
module Enumerable
  def twice = map { |x| x * 2 }
  alias dbl twice
  alias select2 select
end
class Bag
  include Enumerable
  def initialize(v) = @v = v
  def each(&b) = @v.each(&b)
end
p Bag.new([1]).dbl
p [1].dbl
p [1].select2 { |x| x == 1 }
p (1..1).select2 { |x| x == 1 }
