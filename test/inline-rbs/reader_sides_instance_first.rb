# spinel: not-cruby -- a compile-time refusal
# As reader_sides_class_first.rb, with the instance reader first.
class C
  #: () -> Array[Integer]
  def items = @items
  #: () -> Array[String]
  def self.items = @items
  @items = ["a"]
  def initialize = @items = [1]
end
p C.items
p C.new.items
