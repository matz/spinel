# spinel: reject-unsupported: unsupported call
# A method_added hook defined in a reopening of a Module subclass (the
# reopening's header names no superclass): its instances are modules, so
# `alias_method m, m` with a name the run gives stays refused.
class Hooks < Module
  def keep(m) = alias_method(m, m)
end
class Hooks
  def method_added(m) = puts("added #{m}")
end
h = Hooks.new
h.module_eval { def size = 1 }
p h.keep(:size)
