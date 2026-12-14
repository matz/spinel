# One Struct.new of the program cannot take the program's Enumerable
# methods (its block's def has to stay in front), so none is given them.
# (CRuby prints :blk, [1, 2] and [2, 4].)
module Enumerable
  def twice = map { |x| x * 2 }
  def first_two = first(2)
end
class P < Struct.new(:a, :b) { def twice = :blk }
end
p P.new(1, 2).twice, P.new(1, 2).first_two
R = Struct.new(:a, :b)
p R.new(1, 2).twice
