# The code a class-body macro's hook leaves as written sets an attribute of
# an object of another class, which has the name of the instance variable the
# macro reads; and the program's own `initialize` sends a computed setter.
# Neither reaches the class's instance variable, so the macro is expanded
# with the value the class body gave.
class Entry
  attr_accessor :sfx
  def initialize(**kw) = kw.each { |k, v| send("#{k}=", v) }
end

module Registry
  LAST = Entry.new(sfx: "none")
  def self.add(n) = LAST.sfx = n.to_s
end

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  def self.declare(n)
    Registry.add(n) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
p Base.new.body_a, Registry::LAST.sfx
