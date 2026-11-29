# A class-body call passing a block that is a value (a Proc in a constant,
# a Method), not a literal one, to a method of the program's that yields
# it, may define: the record does not follow the value. The macro after
# `with(&PR)` waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.switch
    Base.define_singleton_method(:sfx) { "b" }
    1
  end
  PR = proc { switch }
  def self.with = yield
  def self.declare(n) = nil
  attribute :title
  with(&PR)
  attribute :body
end
p Base.instance_methods(false).sort
