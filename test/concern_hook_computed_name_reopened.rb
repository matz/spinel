# The check beside an expanded hook asks in its own words: a program's
# reopened `String#reverse`, `String#eql?` or `self.equal?` is
# not called for it, and a local argument is read before the name is converted.
module Hook
  def append_features(base)
    super
    base.class_eval(&@blk) if instance_variable_defined?(:@blk)
  end

  def included(base = nil, &block) = base.nil? ? @blk = block : super
end

module Greeter
  extend Hook
  included { def hi = :hi }
end

class Person
  include Greeter
end
p Person.new.hi

module Own
  extend Hook
  def self.included = :own
  def self.equal?(_other) = false
end

class String
  def reverse
    puts "reverse"
    "x"
  end

  def eql?(_other)
    puts "eql?"
    false
  end
end

def call_on(object, name) = object.send(name)
p call_on(String, "name"), call_on(Own, "included")

class Name
  def initialize(&write) = @write = write
  def to_str
    @write.call
    "take"
  end
end

module Box
  def self.take(*args) = args
end

def with_local(object)
  x = 1
  name = Name.new { x = 2 }
  p object.send(name, x), x
end
class Taker
  def take(*args) = args
end
with_local(Box)
with_local(Taker.new)
