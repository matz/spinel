# The block parameter of class_eval and module_eval on a constant is the class (self
# there), read, written or hidden by a nested block's; class_exec with no
# arguments gives the parameter nil.
class Host
  def a = 1
end
x = Host.class_eval { |k| k.name }
p x
Host.module_eval { |k| [1].each { |i| p [k, i, k.new.a] } }
Host.class_eval { |k| [2].each { |k| p k }; p k }
Host.class_eval { |k| p k; k = 3; p k }
Host.class_exec { |k| p k }
Host.class_eval { |k| def b = 2 }
p Host.new.b
Host.class_eval do |k|
  define_method(:host) { k.name }
end
p Host.new.host
