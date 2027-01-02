# public_send by a run-time name of send refuses a private or protected send
# of the program's own, and runs a public one.
class Hidden
  private def send(*args) = [:own, args]
  def greet = 1
end

class Guarded
  protected def send(*args) = [:own, args]
  def greet = 1
end

class Open
  def send(*args) = [:own, args]
  def greet = 1
end

def t
  p yield
rescue NoMethodError => e
  puts e.message
end

name = [:send, :greet].first
t { Hidden.new.public_send(name, :greet) }
t { Guarded.new.public_send(name, :greet) }
t { Open.new.public_send(name, :greet) }
t { Hidden.new.__send__(name, :greet) }
