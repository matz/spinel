class Root
  protected def event = 1
end
class Source < Root
  def event = 2
end
class Forwarder < Source
  private :event unless ARGV.empty?
end

# Reuse one query site across edits to the inherited method.
def query_event(name)
  p Forwarder.public_method_defined?(name, true)
  p Forwarder.private_method_defined?(name, true)
  p Forwarder.protected_method_defined?(name, true)
  p Forwarder.private_method_defined?(name, false)
end
query_event(:event)
class Source
  private :event
end
query_event(:event)
class Source
  remove_method :event
end
query_event(:event)

module Feature
  protected def work = 3
end
class Worker
  def work = 4
end
class Wrapped < Worker
  prepend Feature if ARGV.empty?
  private :work if ARGV.length < 2
end
name = :work
p Wrapped.protected_method_defined?(name, true)
p Wrapped.private_method_defined?(name, true)
p Wrapped.private_method_defined?(name, false)
p Wrapped.protected_method_defined?(:work, true)
