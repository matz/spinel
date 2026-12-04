# An inline signature that is not applied (its parameter type is a class the
# program does not have) is no signature of the extended module's reader: the
# included module's reader keeps its own.
module Shelf
  #: (MissingClass) -> Array[String]
  def items(k) = @items
end
module Counts
  #: () -> Array[Integer]
  def items = @items
end
class C
  extend Shelf
  include Counts
  @items = [0]
  def initialize = @items = [1]
end
p C.items(nil)
p C.new.items
