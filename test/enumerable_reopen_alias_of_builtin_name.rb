# An alias, in a reopened Enumerable, of a def of the body and of a builtin method.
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
