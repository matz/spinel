# define_method with Kernel's instance method named by a literal Hash's
# value: the method binds the builtin.
class Recorder
  define_method(:builtin_class, Kernel.instance_method({ k: :class, j: :emi }[:k]))
  define_method(:frozen_now, Object.instance_method({ "a" => :frozen?, "b" => :x }["a"]))
end
r = Recorder.new
p r.respond_to?(:builtin_class)
p r.builtin_class
p r.frozen_now
