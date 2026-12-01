# `self&.` on a Kernel function: the call runs nothing where self is nil (an
# instance_eval block on nil, a NilClass method, a block on a value that may
# be nil) and runs the function where self is an object
p(nil.instance_eval { self&.puts("never") })
p(nil.instance_eval { self&.format("%d", 1) })
class NilClass
  def sn_puts = self&.puts("nil's")
end
p nil.sn_puts
[nil, 7].each { |v| p(v.instance_eval { self&.format("%d", 4) }) }
def sn_top = self&.puts("top")
p sn_top
class SnK
  def go = self&.format("%d", 2)
end
p SnK.new.go
