# A define_method of a class's own, defined in class_eval text, takes a
# define_method call written in its body, Kernel.instance_method argument and
# all: no method of that name is defined.
class Recorder
  class_eval "def self.define_method(name, meth = nil); nil; end"
  define_method(:builtin_class, Kernel.instance_method(:class))
end

p Recorder.new.respond_to?(:builtin_class)
p Recorder.new.class
