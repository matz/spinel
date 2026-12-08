# A class's own define_method takes a define_method call written in its body,
# Kernel.instance_method argument and all: no method of that name is defined.
class Recorder
  def self.define_method(name, meth = nil)
    nil
  end
  define_method(:builtin_class, Kernel.instance_method(:class))
end

p Recorder.new.respond_to?(:builtin_class)
