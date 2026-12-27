# A class method that a class body calls gives a method another name, one
# the call's arguments tell.

# keeps a method under another name before the class writes it again
class Kept
  def self.keep(name) = alias_method("old_#{name}", name)
  def go = 1
  keep :go
  def go = old_go + 1
end
p Kept.new.go, Kept.new.old_go

# wraps a method in one that calls it, twice
class Wrapped
  def self.wrap(name, tag)
    old = :"#{name}_before_#{tag}"
    alias_method old, name
    define_method(name) { |x| "#{tag}(#{send(old, x)})" }
  end
  def go(x) = "go #{x}"
  wrap :go, :a
  wrap :go, :b
end
p Wrapped.new.go(1), Wrapped.new.go_before_b(2), Wrapped.new.go_before_a(3)

# one per name, in a loop
class Door
  def self.query(*names) = names.each { |n| alias_method "#{n}?", n }
  attr_reader :open, :locked
  query :open, :locked
  def initialize = (@open = true; @locked = false)
end
p Door.new.open?, Door.new.locked?

# from a module the class is extended with, both names given, Symbols or Strings
module Shortcuts
  def shortcut(new_name, old_name) = alias_method(new_name, old_name)
end
class Sized
  extend Shortcuts
  attr_accessor :length
  shortcut :size, :length
  shortcut "size=", "length="
end
s = Sized.new
s.size = 3
p s.length, s.size, Sized.instance_methods(false).sort

# a method of the superclass
class Base
  def self.keep(name) = alias_method(:"base_#{name}", name)
  def go(x = 1) = "B#{x}"
end
class Derived < Base
  keep :go
  def go(x = 2) = "D" + base_go(x)
end
p Derived.new.go, Derived.new.go(5), Base.new.respond_to?(:base_go)

# an alias keeps the method it was made of, also where a subclass overrides that
class Ajar < Door
  def open = :ajar
end
p Ajar.new.open, Ajar.new.open?

# a private method's alias is private
class Hidden
  def self.keep(name) = alias_method("old_#{name}", name)
  def go = 1
  private :go
  keep :go
  def call = old_go
end
p Hidden.new.call
begin
  Hidden.new.old_go
rescue NoMethodError => e
  puts e.message
end

# a class method alias_method of the program's own is the one called
class Own
  def self.alias_method(a, b) = puts("mine #{a} #{b}")
  def self.keep(name) = alias_method("old_#{name}", name)
  def go = 1
  keep :go
end
p Own.new.respond_to?(:old_go)
