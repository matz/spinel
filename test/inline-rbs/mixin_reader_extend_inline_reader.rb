# As mixin_reader_extend_inline_late.rb, with the return annotated inline on
# the module's reader.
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
