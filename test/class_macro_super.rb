# A class method a class body calls whose super reaches another one of the
# program's, a superclass's or an extended module's, runs that one too; and one
# that keeps what attr_accessor answers reads the names it declared.
class Base
  def self.option(name, *more, default: nil, **rest)
    puts "Base.option #{name} #{more.inspect}"
    define_method(name) { default }
    attr_accessor(*more)
  end
end
module Loud
  def option(name, *more, default: nil, **rest)
    puts "Loud"
    super
  end
end
class Mid < Base
  extend Loud
  def self.option(name, *more, default: 1, **rest)
    define_method(:"#{name}?") { true }
    super
  end
end
class Leaf < Mid
  def self.option(name, *more, **o)
    super(name, :extra, default: 7)
  end
  option :size, :a, z: 1
end
l = Leaf.new
p l.size, l.size?, l.extra
p Leaf.instance_methods(false).sort
class Mid
  option :only
end
p Mid.new.only, Mid.instance_methods(false).sort

# a superclass that defines its method again: the last one that ran
class Old
  def self.opt(n) = attr_accessor(n)
end
class Young < Old
  def self.opt(n)
    super
  end
  opt :one
end
class Old
  def self.opt(n) = attr_accessor("new_#{n}")
end
class Young
  opt :two
end
p Young.instance_methods(false).sort

# an attr_accessor of its own above another one
class Parent
  def self.attr_accessor(*n)
    puts "Parent #{n}"
    super
  end
end
class Child < Parent
  def self.attr_accessor(*n)
    puts "Child #{n}"
    super
  end
  attr_accessor :z
end
c = Child.new
c.z = 1
p c.z

# what attr_accessor and a super that reaches it answer
class Kept
  def self.attr_accessor(*names)
    made = super
    p made
    made
  end
  attr_accessor :a, :b
end
p Kept.new.respond_to?(:b)
class Hidden
  def self.secret(*names)
    made = attr_accessor(*names)
    p made
    private(*made)
  end
  secret :a, :b
  def go = (self.a = 1; a)
end
p Hidden.new.go
begin
  Hidden.new.a
rescue NoMethodError => e
  puts e.message
end

# a list handed on by a splat is a new one there
class Handed
  def self.inner(*more)
    more.uniq!
    attr_accessor(*more)
  end
  def self.outer(*names)
    inner(*names)
    define_method(:orig) { names }
  end
  outer :a, :b, :a
end
p Handed.new.orig, Handed.instance_methods(false).sort
