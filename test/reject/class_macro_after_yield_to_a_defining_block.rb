# A yield runs its caller's block: a class-body call of a method that
# yields, given a block (here a Symbol's) whose method defines, still may
# define. The macro after it waits for it, refused.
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
  def self.with_each = yield(self)
  def self.declare(n) = nil
  attribute :title
  with_each(&:switch)
  attribute :body
end
p Base.instance_methods(false).sort
