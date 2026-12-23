# A send of a name the record cannot read, run on the class before the
# alias (here remove_method), may have taken the program's def out: the
# alias then copies the builtin (Hash#[]), which runs the default block,
# here one that defines. The macro after a call of it waits for it,
# refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Reg < Hash
  def [](k) = 0
end
M = :remove_method
Reg.send(M, :[])
class Reg
  alias look []
end
REG = Reg.new { |h, k| Base.switch }
class Base
  extend Macros
  def self.sfx = "a"
  def self.switch
    class << self
      define_method(:sfx) { "b" }
    end
    1
  end
  def self.declare(n) = (REG.look(n) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
