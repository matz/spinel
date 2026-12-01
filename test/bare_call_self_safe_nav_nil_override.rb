# `self&.` on a Kernel function tests self for nil itself, as `&.` does: a
# program's nil? (NilClass's, Object's) does not change which arm runs
class NilClass
  def nil? = false
end
class Object
  def nil? = true
end
p(nil.instance_eval { self&.puts("never") })
p(nil.instance_eval { self&.format("%d-%s", 1, "x") })
p(nil.instance_eval { self&.loop { break :brk } })
class NilClass
  def sn_go = self&.Integer("42")
end
p nil.sn_go
class SnO
end
class Object
  def sn_any
    a = ["%d", 5]
    [self&.format(*a), self&.format("%d", 2)]
  end
end
p nil.sn_any
p SnO.new.sn_any
p 3.sn_any
[nil, SnO.new].each { |o| p(o.instance_eval { self&.puts("a", "b") }) }
