# A method forwarding its block to the method of its own name on an ivar
# that holds an Array, a Hash, or another instance of the same class.
class Set2
  def initialize(n) = @nodes = n
  def none?(&block) = @nodes.none?(&block)
  def any?(&block) = @nodes.any?(&block)
  def all?(&block) = @nodes.all?(&block)
  def count(&block) = @nodes.count(&block)
end

[Set2.new([1, 2]), { 1 => 2 }].each do |n|
  s = Set2.new(n)
  p s.none? { |x| x == 3 }
  p s.any? { |x| x == 3 }
  p s.all? { |x| !x.nil? }
  p s.count { |x| !x.nil? }
end

class Bag
  def initialize(n) = @items = n
  def none?(&block) = @items.none?(&block)
end
p Bag.new([1, 2]).none? { |x| x > 5 }
p Bag.new(Bag.new([7])).none? { |x| x > 5 }
