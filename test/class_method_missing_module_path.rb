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

# A module under a condition: Object's own def still comes first, and an
# include into Class that runs stops the lookup.
module CondObject; private def cond_obj = "cond"; end
class Object; include CondObject if ARGV.size < 5; end
class Object; def cond_obj = "object"; end
puts K.cond_obj

module CondClass; private def cond_cls = "cond"; end
class Class; include CondClass if ARGV.size < 5; end
module Kernel; def cond_cls = "kernel"; end
puts K.cond_cls

# Kernel's public def answers when only Array mixes in the private module.
module OnArray2; private def via_array = "array"; end
class Array; include OnArray2; end
module Kernel; def via_array = "kernel"; end
puts K.via_array

# A module receiver is no instance of Class, so a module that Class
# includes does not stop its lookup.
module ClassOnly; private def class_only = "class"; end
class Class; include ClassOnly; end
class Object; def class_only = "object"; end
module ModK
  def self.method_missing(n, *a) = "mm:#{n}"
end
puts ModK.class_only
puts K.class_only
