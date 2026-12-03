# spinel: not-cruby -- a compile-time refusal
# A class-method reader and an instance reader of @items with two return
# types, the class-method reader first: the class lays out the class
# object's variable and an instance's from one type, so the pair is refused.
class C
  #: () -> Array[String]
  def self.items = @items
  #: () -> Array[Integer]
  def items = @items
  @items = ["a"]
  def initialize = @items = [1]
end
p C.items
p C.new.items
