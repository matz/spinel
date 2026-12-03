# Kernel answers respond_to? for its module functions (Kernel.puts is public
# on the module, though Object's puts is private), with or without a
# reopening of Kernel; a name it lacks is false.
p Kernel.respond_to?(:puts)
p Kernel.respond_to?(:format)
p Kernel.respond_to?(:raise)
p Kernel.respond_to?(:zork)
p Kernel.respond_to?(:puts, true)
p Math.respond_to?(:sqrt)
p Object.respond_to?(:puts)
p Comparable.respond_to?(:puts)
p defined?(Kernel.puts)
module Kernel
  def self.foo = 1
end
p Kernel.respond_to?(:foo), Kernel.respond_to?(:sprintf)
