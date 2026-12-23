# `self::X` and `self.class::X`, a name the class does not have, call the
# class's const_missing even where the top level or a module has the name
X = :top
module M; Y = 1; end

class Base
  def self.const_missing(name) = "#{self} missing #{name}"
  def x = self.class::X
  def y = self.class::Y
  def self.z = self::X
end
class Child < Base; end
class Own < Base; X = :own; end

p Base.new.x, Child.new.x, Own.new.x
p Base.new.y, Child.new.y
p Child.z, Own.z

class Plain; def x = self.class::X; end
begin
  Plain.new.x
rescue NameError => e
  p e.name, e.message
end

# a class whose lookup ends through an included module
LISTED_THERE = 1
module Reader
  def value = self.class::LISTED_THERE
end
class Held
  include Reader
  def self.const_missing(name) = 42
end
p Held.new.value
