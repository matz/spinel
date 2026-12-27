# an attribute, a variable or a constant has no name with a NUL byte, whichever way it is given
class NulName
  def initialize(s) = @s = s
  def to_str = @s
end
def t = p((yield rescue [$!.class, ($!.name.class if $!.is_a?(NameError))]))
o = Object.new
o.instance_variable_set(:@x, 1)
["@x\0y", NulName.new("@x\0y"), :"@x\0y"].each do |n|
  t { o.instance_variable_get(n) }
  t { o.instance_variable_set(n, 2) }
  t { o.instance_variable_defined?(n) }
  t { o.remove_instance_variable(n) }
end
p o.instance_variable_get(:@x)
["a\0b", NulName.new("a\0b")].each { |n| t { Class.new.attr_accessor(n) } }
["A\0B", NulName.new("A\0B")].each do |n|
  p((Object.const_get(n) rescue $!.class))
  p((Object.const_set(n, 1) rescue $!.class))
end
# NameError#name is the String of the conversion
t { Class.new.attr_reader(NulName.new("bad name")) }
t { o.instance_variable_get(NulName.new("bad name")) }
# private_class_method does not ask the hook of the program
class Hook
  def self.respond_to_missing?(*) = true
end
t { Hook.private_class_method(:nope) }
t { Hook.public_class_method("nope") }
# the message has the whole name
["@x\0y", NulName.new("@x\0y"), :"@x\0y"].each { |n| o.instance_variable_get(n) rescue p $!.message.b }
["a\0b", NulName.new("a\0b")].each { |n| Class.new.attr_reader(n) rescue p $!.message.b }
begin
  o.remove_instance_variable(NulName.new("@missing"))
rescue NameError => e
  p e.name, e.message
end
# a builtin class has its methods in several tables
[[File, :basename], [File, :exist?], [Dir, :pwd], [Process, :pid], [Marshal, :dump], [Time, :now], [Regexp, :escape], [Math, :sqrt]].each do |k, n|
  p k.private_class_method(n), k.public_class_method(n)
end
# and one that Fluxpinel has in Ruby can lack a method
ObjectSpace.private_class_method(:garbage_collect, :count_objects)
Thread::Backtrace.private_class_method(:limit)
require "rbconfig"
RbConfig.private_class_method(:expand)
[+"abc", [1], {a: 1}].each do |v|
  [NulName.new("@missing"), "@missing", :@missing].each { |n| v.remove_instance_variable(n) rescue p $!.name }
end
# a variable that is removed leaves nothing for the next error
s = +"abc"
[-> { Object.new.instance_variable_get(:bad) }, -> { nil.nope }, -> { NoSuchConstant }].each do |f|
  s.instance_variable_set(:@x, 1)
  p s.remove_instance_variable("@x")
  f.call
rescue NameError => e
  p e.name
end
# the check asks no hook of the program, and goes by the class and not by its name
class AttachedHook
  def self.__ffi_call(*) = nil
  def self.__ffi_attached?(*) = raise("asked")
end
t { AttachedHook.private_class_method(:nope) }
config = RbConfig
Object.send(:remove_const, :RbConfig)
RbConfig = Class.new
t { RbConfig.private_class_method(:nope) }
p config.private_class_method(:expand)
# the receiver of the error is the class that was asked, and the singleton class of an object is checked too
class Asked; end
begin
  Asked.singleton_class.attr_reader("bad name")
rescue NameError => e
  p e.receiver, e.name
end
begin
  class << Asked; attr_accessor "bad name"; end
rescue NameError => e
  p e.receiver
end
[Object.new, +"a", [1]].each do |v|
  t { v.singleton_class.private_class_method(:nope) }
  p v.singleton_class.private_class_method(:new).equal?(v.singleton_class)
end
m = Module.new.singleton_class
p m.private_class_method(:new).equal?(m)
