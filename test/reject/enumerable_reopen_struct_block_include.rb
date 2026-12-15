# A module the Struct.new block includes is in front of Enumerable, so the
# program's Enumerable methods are not given to that Struct class.
# (CRuby prints :mix.)
module Enumerable
  def twice = map { |x| x * 2 }
end
module Mix
  def twice = :mix
end
class Q < Struct.new(:a, :b) { include Mix }
end
p Q.new(1, 2).twice
