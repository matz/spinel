# a class method that builds through an alias of `new` or `allocate`, run for the class and for the ones below it
class Shape
  attr_reader :size
  def initialize(size) = @size = size
  class << self
    alias make new
    alias_method :blank, :allocate
    def pair(n) = [make(n), self.make(n * 2)]
    def empty = blank
    def each_made(n)
      yield make(n)
    end
  end
end
class Square < Shape
  def size = super * 10
end
class Tiny < Square
  # the alias took the `new` every class has, not this one
  def self.new(n) = super(n + 100)
end
class Named < Shape
  def initialize(size)
    super
    @name = "n#{size}"
  end
  attr_reader :name
end
[Shape, Square, Tiny, Named].each do |k|
  p k.pair(1).map { |s| [s.class, s.size] }
  p k.empty.class
  k.each_made(3) { |s| p s.size }
end
p Square.pair(2).map(&:size), Tiny.pair(2).map(&:size), Tiny.new(1).size
p Named.pair(4).map(&:name)
p Square.empty.class, Square.make(7).size
