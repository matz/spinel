# Builtin and program class aliases resolve through ClassRef / node_class[]
# without mutating AST constant names: class methods, constructors, allocate,
# scoped constants, is_a?/kind_of?/instance_of?, ===, case/when, and rescue.
S = String
p S.new("hi"), S.allocate.class, "x".is_a?(S), "x".instance_of?(S), (case "x" when S then :str else :no end)

I = Integer
p 5.is_a?(I), 5.kind_of?(I), 5.instance_of?(I), (case 5 when I then :int else :no end), I === 5

F = File
p F.basename("/a/b/c.rb"), F::SEPARATOR

M = Math
p M.sqrt(9.0), M::PI.round(2)

R = Regexp
p R.new("ab").match?("zab"), R.escape("a.b")

X = ArgumentError
begin
  raise X.new("bad")
rescue X => e
  p e.message, e.is_a?(X), (case e when X then :arg else :no end)
end

module Mod
  class Err < StandardError
    CODE = 42
    def foo = :foo
  end
  F2 = File
  I2 = Integer
end
E = Mod::Err
p E.constants, E.superclass, E.ancestors.first(2), E.new("m").foo, E.is_a?(Class)
p Mod::Err.new.is_a?(E), (case Mod::Err.new when E then :err else :no end), E === Mod::Err.new
p Mod::F2.basename("/x/y.rb"), 7.is_a?(Mod::I2), Mod::I2 === 7

module Box
  class File
    def self.basename(x) = "box:" + x
  end
end
p Box::File.basename("z")
