# A private method of a module hides Object's public one from a class-side
# call only where the module stands on the class object's lookup path:
# mixed into Class, Module, Object or Kernel. A module that only String or
# Array includes stands on no class object's path. Object's own method comes
# ahead of the modules Object includes, but not ahead of its prepends.
class K
  def self.method_missing(n, *a) = "mm:#{n}"
  def self.respond_to_missing?(*) = true
end

module OnString; private def on_string = "string"; end
class String; include OnString; end
class Object; def on_string = "object"; end
puts K.on_string
p "x".respond_to?(:on_string)

module OnArray; private def on_array = "array"; end
class Array; include OnArray; end
class Object; def on_array = "object"; end
puts K.on_array

module Included; private def own_first = "inc"; end
class Object; include Included; end
class Object; def own_first = "object"; end
puts K.own_first

class Object; def own_before = "object"; end
module Included2; private def own_before = "inc"; end
class Object; include Included2; end
puts K.own_before

module Prepended; private def pre = "pre"; end
class Object; prepend Prepended; end
class Object; def pre = "object"; end
puts K.pre

module OnModule; private def on_mod = "mod"; end
class Module; include OnModule; end
class Object; def on_mod = "object"; end
puts K.on_mod

module OnKernel; private def on_kernel = "kernel"; end
module Kernel; include OnKernel; end
class Object; def on_kernel = "object"; end
puts K.on_kernel
