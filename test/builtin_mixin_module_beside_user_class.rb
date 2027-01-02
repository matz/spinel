# A module mixed into one builtin and into a class of the program's own:
# a bare call in it is self's in both, the builtin's method on a Random and
# the class's own on the other.
module Draws
  def pair = bytes(2)
  def number = random_number(10)
  private def helper = pair.bytesize
  def size_of_pair = helper
end
class Random
  include Draws
end
class Fixed
  include Draws
  def bytes(n) = "ab" * n
  def random_number(n) = n - 1
end
p Random.new(3).pair.bytesize, (0...10).cover?(Random.new(3).number)
p Fixed.new.pair, Fixed.new.number, Fixed.new.size_of_pair, Random.new.size_of_pair
