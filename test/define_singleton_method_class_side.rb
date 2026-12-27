# A module's method that runs on a class or a module defines a method there,
# also where the module comes in through another one.
module Inner
  def build = define_singleton_method(:q) { 7 }
end
module Outer
  include Inner
  module_function :build
end
Outer.build
p Outer.q

module Low
  def make = define_singleton_method(:r) { 8 }
end
module Mid; include Low; end
module Top
  include Mid
  extend self
end
Top.make
p Top.r

# A send of the class's own runs.
class Sender
  def send(*args) = [:own, args]
  def bare = send(:define_singleton_method, :q)
  def on_self = self.send(:define_singleton_method, :q) { 1 }
end
class Below < Sender
  def below = send(:define_singleton_method, :q)
end
p Sender.new.bare, Sender.new.on_self, Below.new.below

# A superclass or a module under another name, and a superclass made in place.
Kind = Module
class Named < Kind
  def fix
    define_singleton_method(:q) { 7 }
    :named
  end
end
class Made < Class.new(Module)
  def fix
    define_singleton_method(:q) { 7 }
    :made
  end
end
p Named.new.fix, Made.new.fix

module Builds
  def make = define_singleton_method(:made) { 9 }
end
Other = Builds
class Built
  extend Other
end
Built.make
p Built.made
