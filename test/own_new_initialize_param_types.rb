# A class with its own `new` hands initialize what that method passes, not
# what the caller wrote: an Integer beside a Float cutover.
class Span
  class << self
    def new(a, b, scale = 1)
      build(a * b, scale)
    end

    def build(size, scale)
      made = allocate
      made.__send__(:initialize, size, scale)
      made
    end
  end

  def initialize(size, scale)
    @size = size
    @scale = Float(scale.to_f)
  end

  def to_s = "#{@size} #{@scale}"
end

b = 3
puts Span.new(2, b, 1.5)
puts Span.new(2, b, Float::INFINITY)
puts Span.new(2, b)

# the same through super
class Tag
  def self.new(id, name) = super(name, id)

  def initialize(name, id)
    @text = "#{name}/#{id}"
  end

  attr_reader :text
end

ids = [7, 8]
n = 1
puts Tag.new(ids[n], "x").text
puts Tag.new(n, :y).text

# initialize run again on the object, beside a plain `new`
class Cell
  def initialize(v)
    @v = v.inspect
  end

  def reset(v)
    initialize(v)
    self
  end

  attr_reader :v
end

puts Cell.new(ids[0]).v
puts Cell.new(n).reset("text").v
puts Cell.new(n).reset(2.5).v
