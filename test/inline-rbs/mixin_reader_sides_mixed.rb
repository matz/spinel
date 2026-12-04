# As mixin_reader_extend_and_include.rb, with the extended module's reader
# annotated inline and the included module's reader in a --rbs file: with two
# return types neither signature is applied to the class's copies.
module Shelf
  #: () -> Array[String]
  def items = @items
end
module Counts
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
