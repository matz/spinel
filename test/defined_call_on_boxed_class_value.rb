# defined?(r.m) and r.respond_to?(:m) with r a core class or module read out
# of a value of more than one type: its own functions (Kernel.puts,
# Math.sqrt) answer as they do for the constant.
p defined?(Kernel.puts)
p defined?([Kernel, 1][0].puts)
p defined?([Kernel, 1][0].format)
p defined?([Kernel, 1][0].zork)
p defined?(([Math, 1][0].sqrt))
k = [Kernel, 1][0]
p defined?(k.puts)
p k.respond_to?(:puts)
p k.respond_to?(:zork)
p [Math, 1][0].respond_to?(:sqrt)
p [Process, 1][0].respond_to?(:pid)
p [Comparable, 1][0].respond_to?(:puts)
p [String, 1][0].respond_to?(:puts)
p [Kernel, 1][0].respond_to?(:new)
class Foo
  def self.bar = 1
end
f = [Foo, 1][0]
p f.respond_to?(:bar), f.respond_to?(:zork)
p defined?(f.bar), defined?(f.zork)
w = ["a", 1][0]
p defined?(w.upcase), defined?([w, 1][0].upcase)
