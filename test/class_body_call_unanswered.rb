# A call in a class body that the class does not answer raises, also where
# another class or module of the program has an instance method of the name.
module Maker
  def make(*names) = puts("made #{names} for #{self}")
end

begin
  class Plain
    make :x
  end
rescue NoMethodError => e
  puts e.message
end

# an include gives the method to the instances
begin
  class Included
    include Maker
    make :x
  end
rescue NoMethodError => e
  puts e.message
end

# an extend_object that calls no super mixes nothing in
module Kept
  def self.extend_object(base); end
  def make(name) = puts("kept #{name}")
end
begin
  module Opened
    extend Kept
    make :x, 1
  end
rescue NoMethodError => e
  puts e.message
end

# a bare name
begin
  class Bare
    make
  end
rescue NameError => e
  puts e.message, e.class
end

# a method of Class is none of a module's
class Class
  def only_classes(name) = puts("#{name} in #{self}")
end
class Klass
  only_classes 1
end
begin
  module Mod
    only_classes 2
  end
rescue NoMethodError => e
  puts e.message
end

# answered: extended, inherited, through a hook, by every class, by method_missing
class Base
  extend Maker
  make :a
end
class Derived < Base
  make :b
end
module Hooked
  def self.included(base) = base.extend(Maker)
end
class Through
  include Hooked
  make :c
end
class Module
  def tag(name) = puts("tag #{name}")
end
class Other
  def tag(name) = name
  def shout(name) = name
end
module Kernel
  def shout(name) = puts("shout #{name}")
end
class Every
  tag 1
  shout 2
end
class Missing
  def self.method_missing(name, *args) = puts("missing #{name} #{args}")
  def self.respond_to_missing?(*) = true
  make :d
end
