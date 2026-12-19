# The two entries survive either order of the definitions.
class Object
  def earlier = 1
end
module Kernel
  private def earlier = 2
  def event = 3
end
def query_event(name)
  p Object.method_defined?(name, false)
  p Object.method_defined?(:event, false)
end
name = :event
p Object.method_defined?(name, false)
query_event(name)
class Object
  def event = 4
end
p Object.method_defined?(name, false)
p Object.method_defined?(:event, false)
query_event(name)
p Kernel.method_defined?(name, false)
name = :earlier
p Object.public_method_defined?(name, false)
p Object.public_method_defined?(:earlier, false)
p Kernel.private_method_defined?(name, false)

module Kernel
  def kernel_event = 5
end
class Object
  private def event = 6
end
def query_copies(name)
  p Object.method_defined?(:kernel_event, false)
  p Kernel.private_method_defined?(name, false)
  p Object.private_method_defined?(name, false)
end
query_copies(:event)
