# A bare `include?(M)` in a class method asks the class, whatever unrelated class defines an include? of its own.
class Drop
  def each; end

  def self.walks? = include?(Enumerable)
  def self.sent? = send(:include?, Enumerable)
  def self.in_block? = [Comparable, Enumerable].map { |m| include?(m) }
end
class Cart < Drop
  include Enumerable
end
class Rel
  def self.include?(x) = x == 1
end
p Cart.walks?, Drop.walks?
p Cart.sent?, Drop.sent?
p Cart.in_block?, Drop.in_block?
p Rel.include?(1), Rel.include?(Enumerable)
