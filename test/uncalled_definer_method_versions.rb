# A definer of a computed name that is never called does not change which
# version of a method the calls of a class body reach.
class Redefined
  def self.make(name, &body) = define_method(name, &body)
  def m = 1
  def self.t = new.m
  t
  p t
  def m = 2
  t
  p t
end

class Undefined
  def self.make(name) = define_method(name) { 9 }
  def m = 1
  def self.t = new.m
  p t
  undef_method(:m)
  begin
    t
  rescue NoMethodError => e
    p e.name
  end
end

class Base
  def m = 7
end

class Overridden < Base
  def self.make(name) = attr_reader(name)
  def m = 5
  def self.t = new.m
  p t
  undef_method(:m)
  begin
    t
  rescue NoMethodError => e
    p e.name
  end
  p Base.new.m
end

class Reopened
  def m = 3
  def self.t = new.m
end
p Reopened.t
class Reopened
  undef_method(:m)
end
begin
  Reopened.t
rescue NoMethodError => e
  p e.name
end
