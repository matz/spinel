# spinel: not-cruby -- a compile-time refusal
# As mixin_reader_extend.rb, with the class's instance variable declared
# inline: the --rbs return on the extended module's reader is the class
# object's ivar, and the instance declaration of the same name with another
# type is refused.
module M
  def items = @items
end
class C
  # @rbs @items: Array[Integer]

  extend M
  @items = ["a"]
  def initialize = @items = [1]
  def own = @items
end
p C.new.own
