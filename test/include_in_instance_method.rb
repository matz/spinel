# An include or prepend in an instance method of a class runs on an object
# of the class, which has no such method: NoMethodError where it runs, and
# nothing is mixed in. It was skipped as a class body's declaration, so the
# method ran on past it.
module Greet
  def hi = :hi
end

class Host
  def go
    include Greet
    :after
  end

  def pre
    prepend Greet
  end

  private def hidden
    include Greet
  end

  def run_hidden = hidden
end

class Kid < Host
end

def attempt
  p yield
rescue NoMethodError => e
  p [e.class, e.name, e.receiver.class]
  puts e.message
end

attempt { Host.new.go }
attempt { Host.new.pre }
attempt { Host.new.run_hidden }
attempt { Kid.new.go }
p Host.include?(Greet)
p Host.new.respond_to?(:hi)

# a class of the program's that defines its own include is called
class Own
  def include(m) = "own #{m}"
  def go = include(Greet)
end
p Own.new.go
