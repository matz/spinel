# A super into Enumerable#to_set from a class under Array makes the Set of
# the object's elements.
class Bare < Array
  def to_set = super
end
class Block < Array
  def to_set(&b) = super(&b)
end
class Rest < Array
  def to_set(*a, &b) = super(*a, &b)
end
class Sized < Array
  def to_set = super.size
end

p Bare[3, 1, 3].to_set
p Block[3, 1, 3].to_set, Block[3, 1, 3].to_set { |e| e.to_s }
p Rest["a", :b, "a"].to_set, Rest[1, 2, 3].to_set { |e| e % 2 }
p Sized[1, 1, 2].to_set
p Bare.new.to_set
