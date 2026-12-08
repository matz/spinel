# A boxed receiver that may be a Class with its own `none?`: the arm for any
# other value converts a Hash ahead of the block's walk, which reads it.
class Model
  def self.none? = true
  def self.any? = false
  def self.count = 7
end
class Bag
  def none? = false
  def any? = true
  def count = 9
end
def none_of(x) = x.none? { |k, v| v == 2 }
def any_of(x) = x.any? { |k, v| v == 3 }
def count_of(x) = x.count { |k, v| v.is_a?(Integer) }
[[[1, 2]], { 1 => 2, "a" => 3 }, Model, Bag.new].each do |x|
  p [none_of(x), any_of(x), count_of(x)]
end
