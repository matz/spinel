# A replacement of `new` on another class leaves an alias of `new` in
# `class << self` callable through an instance's class.

class Item
  class << self
    alias make new
  end
  def again = self.class.make
end

class Other; end
Other.define_singleton_method(:new) { :other }

class Named; end
Named.define_singleton_method("t" + "ag") { :dynamic }

p Item.new.again.class
p Other.new
