# `public_send` by a name the program computes refuses a private method that an alias names `send`; `__send__` runs it.
module Mixed
  private def own(*args) = [:mixed, args]
  alias send own
end

class Aliased
  def greet = 1
  private def own(*args) = [:own, args]
  alias send own
end

class AliasedLater
  def greet = 1
  def own(*args) = [:own, args]
  private :own
  alias_method :send, :own
end

class Including
  include Mixed
  def greet = 1
end

class OfClass
  class << self
    private def own(*args) = [:class, args]
    alias send own
    def greet = 1
  end
end

def t
  p yield
rescue NoMethodError => e
  puts e.message
end

name = [:send, :greet].first
t { Aliased.new.public_send(name, :greet) }
t { AliasedLater.new.public_send(name, :greet) }
t { Including.new.public_send(name, :greet) }
t { OfClass.public_send(name, :greet) }
t { Aliased.new.__send__(name, :greet) }
t { Including.new.__send__(name, :greet) }
t { OfClass.__send__(name, :greet) }
