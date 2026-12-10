# A class method respond_to_missing? whose bare super reaches Kernel's: false, so respond_to? answers by the method table
class Base
  class << self
    def respond_to_missing?(method_name, include_private = false)
      super
    end
  end
end

class Shape
  def self.respond_to_missing?(name, priv = false)
    $asked = name
    super
  end
end

class Square < Shape
end

p Base.respond_to?(:nope)
p Base.respond_to?(:new)
p Shape.respond_to?(:edges)
p $asked
p Square.respond_to?(:sides, true)
p $asked
p Base.send(:respond_to_missing?, :x, false)
