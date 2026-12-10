# spinel: reject-unsupported: unsupported call
# A method_added hook in a subclass of a Module subclass: the same.
class Hooks < Module
  def keep(m) = alias_method(m, m)
end
class Sub < Hooks
  def method_added(m) = puts("added #{m}")
end
h = Sub.new
h.module_eval { def size = 1 }
p h.keep(:size)
