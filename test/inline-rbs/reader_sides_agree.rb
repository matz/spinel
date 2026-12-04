# A class-method reader and an instance reader of @items with one return
# type, and a write through each side's writer.
class C
  class << self
    attr_writer :items
  end
  attr_writer :items
  #: () -> Array[String]
  def self.items = @items
  #: () -> Array[String]
  def items = @items
  @items = ["a"]
  def initialize = @items = ["b"]
end
C.items = ["c"]
c = C.new
c.items = ["d"]
p C.items
p c.items
