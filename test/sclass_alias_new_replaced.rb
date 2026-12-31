# An alias of `new` in `class << self` keeps the original constructor when
# `new` is replaced via define_singleton_method or on a Class.new subclass.

class Item
  class << self
    alias make new
  end
end
Item.define_singleton_method(:new) { :replacement }
p Item.make.class
p Item.new

class Base
  class << self
    alias make new
  end
end
Child = Class.new(Base)
class Child
  def self.new = :replacement
end
p Child.make.class
p Child.new
