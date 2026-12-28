# As mixin_reader_extend.rb, with the class's instance variable declared
# inline with another type than the --rbs return on the extended module's
# reader, whose ivar is the class object's.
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
