# spinel: reject-define-method-name
# A send of a name the run picks reaches a method that writes the instance
# variable the macro then reads through a reader: Ruby defines body_b, so
# the macro is not expanded with the value the class body wrote.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

NAME = ARGV.size > 9 ? :quiet : :flip

class Base
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  def self.flip(x) = @sfx = x
  def self.declare(n)
    send(NAME, "b") if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
