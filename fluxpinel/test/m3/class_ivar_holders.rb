classes = [Class.new, Class.new, Module.new, String, Integer]
classes.each_with_index { |c, i| c.instance_variable_set(:@tag, ["tag", i]) }
class Child < classes.first
end
p Child.instance_variable_defined?(:@tag)
Child.instance_variable_set(:@tag, "child")
error = RuntimeError.new("err")
error.instance_variable_set(:@tag, "error")
GC.start
p classes.map { |c| c.instance_variable_get(:@tag) }
p error.instance_variable_get(:@tag)
p Child.instance_variable_get(:@tag)
p classes.last.remove_instance_variable(:@tag)
p classes.last.instance_variable_defined?(:@tag)
