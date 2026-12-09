# The receiver's class is known (only Lazy values are passed): the call of
# a protected method the subclass defines, from a method of the superclass,
# runs when self is an instance of the subclass.
class Base
  def initialize(items)
    @items = items
  end

  def same?(other) = items == other.items

  def sizes(other) = [other].map { |o| o.items.size }

  def maybe(other) = (other.items if other.is_a?(Base))

  protected
    attr_reader :items
end

class Lazy < Base
  protected
    def items
      @items.map { |item| item }
    end
end

a = Lazy.new([1, 2])
p a.same?(Lazy.new([1, 2]))
p a.same?(Lazy.new([3]))
p a.sizes(Lazy.new([1, 2, 3]))
p a.maybe(Lazy.new([7]))
