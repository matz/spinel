# Two annotated readers of @items in one class, one from an extended module
# and one from an included module: the first reads the class object's
# variable and the second an instance's. The class lays out both from one
# type, so with two return types neither signature is applied to the
# class's copies, with a warning for each, and the program runs.
module Shelf
  #: () -> Array[String]
  def items = @items
end
module Counts
  #: () -> Array[Integer]
  def items = @items
end
class C
  extend Shelf
  include Counts
  @items = ["a"]
  def initialize = @items = [1]
end
p C.items
p C.new.items
