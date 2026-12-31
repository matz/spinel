# Names a class object answers as an Object, made after the call: the call as
# written answers them, ahead of the class's own method_missing.
def ask(n)
  case n
  when 0 then Shell.from_kernel(1)
  when 2 then Shell.from_object(1)
  when 3 then Shell.from_top(1)
  end
rescue NoMethodError => e
  e.message
end
module Shell; end
[0, 2, 3].each { |i| p ask(i) }
module Kernel
  def from_kernel(x) = [:kernel, x]
end
class Object
  def from_object(x) = [:object, x]
end
public def from_top(x) = [:top, x]
[0, 2, 3].each { |i| p ask(i) }
module Shell
  def self.method_missing(name, *args) = [name, args]
  def self.respond_to_missing?(*) = true
end
[0, 2, 3].each { |i| p ask(i) }

module Vars
  def from_extend(x) = [:extend, x]
end
class Box; end
def ask_box = Box.from_extend(1)
Box.extend(Vars)
p ask_box
class Box
  def self.method_missing(name, *args) = [:hook, name, args]
  def self.respond_to_missing?(*) = true
end
p ask_box, Box.from_other(2)

module Shared
  def from_mixin(x) = [:mixin, x]
end
class Crate; end
def ask_crate
  Crate.from_mixin(1)
rescue NoMethodError => e
  e.message
end
p ask_crate
class Object
  include Shared
end
p ask_crate
class Crate
  def self.method_missing(name, *args) = [:hook, name, args]
  def self.respond_to_missing?(*) = true
end
p ask_crate, Crate.from_nowhere(2)
