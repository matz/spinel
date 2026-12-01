# An alias written before the program's def of its old name copies the
# builtin the old name finds there (Hash#[], which runs the default
# block), not the later def: a call of the alias may run a block the
# program stored, here one that defines. The macro after it waits for
# it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Reg < Hash
  alias_method :look, :[]
  def [](k) = 0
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
