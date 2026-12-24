# The code a class-body macro's hook leaves as written calls, on itself, a
# method that has the name of one of the class that writes the instance
# variable the macro reads. The class's own is not run, so the macro is
# expanded with the value the class body gave.
module Counter
  @sfx = 0
  def self.flip = @sfx += 1
  def self.add(n) = flip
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
  def self.flip = @sfx = "b"
  def self.declare(n)
    Counter.add(n) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
p Base.new.body_a
p Counter.flip
Base.flip
p Base.sfx
