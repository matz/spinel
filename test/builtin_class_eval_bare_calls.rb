# A receiverless call in a block that class_eval, class_exec, module_eval or
# module_exec runs on a builtin class is that class's, as in a reopening of
# it. A block that held no def ran them on main: a NameError, a refusal, or
# a top-level method of the name without a word.
p String.class_eval { name }, Comparable.module_eval { name }
p Array.class_exec(2) { |n| [name, n] }, Kernel.module_exec { to_s }
p Integer.class_eval { |k| [k, k == self, name] }
p Hash.class_eval { method_defined?(:fetch) }
p String.class_eval { ancestors.include?(Comparable) }
p String.class_eval { instance_method(:upcase).name }
p Float.class_eval { [1, 2].map { |i| "#{name}#{i}" } }

def name = :top
p String.class_eval { name }, name

# a block that defines is the reopening it was
String.class_eval { attr_accessor :tagx }
String.class_eval { define_method(:dbl) { self * 2 } }
String.class_eval { def zork = "z#{size}" }
p "ab".dbl, "ab".zork
