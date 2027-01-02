# An ivar in a class_eval block on a class a Class.new makes at each
# evaluation is that class's own, the classes one call makes in a loop
# and a module of a list among them.
def mk(n)
  k = Class.new { def v = 1 }
  k.class_eval { @civ = n }
  [k.class_eval { @civ }, @civ.inspect]
end
p mk(1), mk(2)

def each_made(n) = (1..n).map { |i| k = Class.new { def v = 1 }; k.class_eval { @civ = i }; k }
a = each_made(3)
p a.map { |k| k.class_eval { @civ } }, a.map { |k| k.instance_variable_get(:@civ) }

mods = []
3.times { |i| mods << Module.new; mods.last.module_eval { @n = i.to_s } }
p mods.map { |m| m.module_eval { @n } }

class C; end
def tag(k, v) = k.class_eval { @t = v }
list = [C, Class.new, Module.new]
list.each_with_index { |k, i| tag(k, i) }
p list.map { |k| k.class_eval { @t } }
