# A mixin hook asks about the class in programs where the class chain, a
# visibility word, a later def or a repeated mixin reads what the mixin brought.
module Asked
  def self.included(base) = puts("included #{base.name}")
  def self.extended(base) = puts("extended #{base.name}")
  def self.prepended(base)
    p(base.new.foo)
  rescue NoMethodError
    puts "no foo yet"
  end
end

module Name
  def foo = [:name, *super]
end

class Root
  def self.foo = [:root]
  extend Name
end

class Leaf < Root
  include Asked
  extend Name
end
p Leaf.foo

module Hidden
  private def bar = :bar
end

class Shown
  include Asked
  include Hidden
  public :bar
end
p Shown.new.bar

class Opened
  extend Asked
  extend Hidden
  public_class_method :bar
end
p Opened.bar

module Two
  def foo = [:two]
end

class Low
  def foo = [:low]
end

class Mid < Low
  prepend Asked
  include Two
end

class Top < Mid
  prepend Asked
  def foo = [:top, *super]
end
p Top.new.foo

module Told
  def method_added(name)
    super
    puts "added #{name}"
  end
end

class Base
  extend Told
end

class Sub < Base
  extend Told
  def baz = 1
end
