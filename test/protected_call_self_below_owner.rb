# A protected method that a subclass defines, called on another instance
# from a method of the superclass, is open when self is an instance of
# the subclass.
class Base
  def initialize(items)
    @items = items
  end

  def same?(other)
    other.class == self.class && items == other.items
  end

  def peek(other) = other.items

  def sizes(other) = [other].map { |o| o.items.size }

  protected
    attr_reader :items
end

class Lazy < Base
  protected
    def items
      @items.map { |item| item }
    end
end

p Base.new([1]).same?(Base.new([1]))
p Lazy.new([1]).same?(Lazy.new([1]))
others = [Base.new([3]), Lazy.new([4])]
others.each { |o| p Lazy.new([1]).peek(o) }
others.each do |o|
  p Base.new([1]).peek(o)
rescue NoMethodError => e
  puts e.message
end
begin
  Lazy.new([1]).items
rescue NoMethodError => e
  puts e.message
end
p Lazy.new([1]).sizes(Lazy.new([1, 2]))
begin
  p Base.new([1]).sizes(Lazy.new([1, 2]))
rescue NoMethodError => e
  puts e.message
end
class Other
  def peek(x) = x.items
end
[Base.new([1]), Lazy.new([1])].each do |o|
  Other.new.peek(o)
rescue NoMethodError => e
  puts e.message
end
