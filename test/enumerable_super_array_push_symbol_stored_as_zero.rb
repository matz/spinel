class Bag
  include Enumerable
  def initialize(a); @a = a; end
  def each(&b) = (@a.each(&b); self)
  def to_a = super << :s
end
p Bag.new([3, 1, 2]).to_a
