# A class method that a class body calls gives a method it defines a visibility:
# `private name`, `private define_method(name) { }`, `private attr_reader(name)`.

def denied
  yield
rescue NoMethodError => e
  puts e.message
end

class Named
  def self.hidden(name)
    define_method(name) { "h_#{name}" }
    private name
  end
  hidden :go
  hidden "stop"
  def call = [go, stop]
end
p Named.new.call
denied { Named.new.go }
denied { Named.new.stop }
p Named.private_instance_methods(false).sort, Named.public_method_defined?(:go)

class Wrapped
  def self.hidden(name)
    private define_method(name) { |x = 1| [name, x] }
  end
  hidden :go
  def call = go(2)
end
p Wrapped.new.call
denied { Wrapped.new.go }

class Guarded
  def self.guarded(name)
    define_method("#{name}_raw") { 3 }
    protected "#{name}_raw"
    define_method(name) { |o| o.size_raw + 1 }
  end
  guarded :size
end
p Guarded.new.size(Guarded.new)
denied { Guarded.new.size_raw }

class Accessor
  def self.counter(name)
    private attr_accessor(name)
    define_method("bump_#{name}") { send("#{name}=", send(name).to_i + 1); send(name) }
  end
  def self.reader(name)
    attr_reader name
    private name
  end
  counter :n
  reader :age
  def initialize = @age = 7
  def show = age
end
a = Accessor.new
p a.bump_n, a.bump_n, a.show
denied { a.n }
denied { a.n = 1 }
denied { a.age }

# the last word wins, and a condition on the name is followed
class Reopened
  def self.maybe(name)
    define_method(name) { name }
    private name
    public name if name == :open
  end
  maybe :open
  maybe :shut
end
p Reopened.new.open
denied { Reopened.new.shut }

# from a module the class extends, and in a subclass
module Hiding
  def hidden(a, b)
    define_method(a) { 1 }
    define_method(b) { 2 }
    private a, b
  end
end
class Base
  extend Hiding
  hidden :x, :y
  def sum = x + y
end
class Sub < Base
  def x = 10
end
p Base.new.sum, Sub.new.x, Sub.new.sum
denied { Base.new.x }
denied { Sub.new.y }

# a word alone, on a method the class has
class Later
  def go = 1
  def self.hide(name) = private(name)
  hide :go
  def call = go
end
p Later.new.call
denied { Later.new.go }
