# spinel: not-cruby -- a compile-time refusal
# As mixin_reader_extend_inline_late.rb, with the return annotated inline on
# the module's reader: the extended reader's pin is the class object's, and
# a later inline declaration of the instance variable of that name with
# another type is refused.
module M
  #: () -> Array[String]
  def items = @items
end
class C
  extend M
  @items = ["a"]
end
class C
  # @rbs @items: Array[Integer]

  def initialize = @items = [1]
  def own = @items
end
p C.new.own
