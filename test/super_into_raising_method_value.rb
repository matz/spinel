# A super into a method that can only raise is a C call with no value. Read
# where the method answers a number or a String, it did not compile.
class Base
  def y = super + 1
end

class Child < Base
  def initialize(f) = @f = f

  def returned
    return y_up if @f
    7
  end

  def y_up = 1
end

class Returned < Base
  def initialize(f) = @f = f
  def y
    return super if @f
    7
  end
end

class Parens < Base
  def initialize(f) = @f = f
  def y
    return super() if @f
    7
  end
end

class Ternary < Base
  def initialize(f) = @f = f
  def y = @f ? super : 7
end

class Branch < Base
  def initialize(f) = @f = f
  def y
    if @f
      super
    else
      7
    end
  end
end

class Interpolated < Base
  def initialize(f) = @f = f
  def y = @f ? "#{super}" : "7"
end

class AndReturn < Base
  def initialize(f) = @f = f
  def y
    @f and return super
    7
  end
end

class FromBlock < Base
  def initialize(f) = @f = f
  def y
    [1].each { return super if @f }
    7
  end
end

def read(o)
  p o.y
rescue NoMethodError => e
  p e.name
end

[Returned, Parens, Ternary, Branch, Interpolated, AndReturn, FromBlock].each do |k|
  read(k.new(false))
  read(k.new(true))
end
p Child.new(true).returned

# The same through an object's own def over an accessor: the accessor's guard
# returns super into the def.
class Holder
  def open_y
    class << self; attr_accessor :y; end
    self
  end
end

o = Holder.new
o.open_y
o.y = 7
p o.y

def o.y = super + 1
read(o)
