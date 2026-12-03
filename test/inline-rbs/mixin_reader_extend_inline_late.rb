# spinel: not-cruby -- a compile-time refusal
# As mixin_reader_extend_inline.rb, with the declaration in a later opening
# of the class than the `extend`.
module M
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
