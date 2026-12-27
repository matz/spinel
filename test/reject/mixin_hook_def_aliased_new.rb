# A program that may define its own `new` (here an alias of a method that
# answers a class) can make `Factory.new` answer the base. A hook that
# calls a definer on such a value, under an include in a block that may
# not run, is refused.
class Box
  def hi = 1
end

class Factory
  class << self
    def make = Box
    alias new make
  end
end

module Tracked
  def self.included(base)
    r = Factory.new
    r.alias_method(:hi2, :hi)
  end
end

class Box
  [1, 2].each { |i| include Tracked if i == 5 }
end
p Box.method_defined?(:hi2)
