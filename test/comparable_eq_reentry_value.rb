# spinel: share
# A small object whose fields are never written again is compiled by value,
# with no address for the recursion guard to know it by: one whose <=> asks ==
# again keeps its pointer, and the outermost == answers false.
class Own
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def same?(o) = self == o
  def <=>(o) = same?(o) ? 0 : 1
end

p Own.new(1) == 5, Own.new(1) != 5, Own.new(1) == nil, Own.new(1) == :a
p Own.new(1) == "a", Own.new(1) == 1.5, Own.new(1) === [1]

class Typed
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  #: (Integer) -> Integer
  def <=>(o) = self == o ? 0 : 1
end

p Typed.new(1) == 5, Typed.new(1) != 5
