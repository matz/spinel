# An alias copies the method its old name finds where it runs. A def of
# the name under a condition may not have run there, and then the alias
# copies the builtin (Hash#[]), which runs the default block, here one that
# defines. The macro after a call of it waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Reg < Hash
  def [](k) = 0 if ARGV.size > 5
  alias look []
end
REG = Reg.new { |h, k| Base.switch }
class Base
  extend Macros
  def self.sfx = "a"
  def self.switch
    Base.define_singleton_method(:sfx) { "b" }
    1
  end
  def self.declare(n) = (REG.look(n) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
