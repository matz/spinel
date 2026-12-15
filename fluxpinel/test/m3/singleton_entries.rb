# The singleton class of a class has the entries of its ancestors, as a
# class has. An extend is an include into the singleton class. A class
# method and its super go along the entries, then along those of Class.

def show
  p yield
rescue => e
  p [e.class, e.message]
end

# a module that a class extends two times is there one time
module Seen
  def inherited(sub)
    ($seen ||= []) << sub.name
    super
  end
end
class Watched
  extend Seen
  extend Seen
end
class Watcher < Watched; end
p $seen, Watched.singleton_class.ancestors.take(3)

# the superclass and the subclass extend one module
module Tag; def tag = [:tag, *super]; end
class Plain; def self.tag = [:plain]; end
class Upper < Plain; extend Tag; end
class Lower < Upper; extend Tag; def self.tag = [:lower, *super]; end
p Lower.tag, Lower.singleton_class.ancestors.take(4)
# the subclass first: an entry for each
class Upper2 < Plain; end
class Lower2 < Upper2; extend Tag; def self.tag = [:lower2, *super]; end
class Upper2; extend Tag; end
p Lower2.tag, Lower2.singleton_class.ancestors.take(5)

# a prepend and an include into the singleton class
module Pre; def chain = [:pre, *super]; end
module Ext; def chain = [:ext]; end
class Full
  extend Ext
  singleton_class.prepend Pre
  singleton_class.prepend Pre
  def self.chain = [:full, *super]
end
p Full.chain, Full.singleton_class.ancestors.take(4)
p Full.singleton_class.include?(Ext), Full.singleton_class.include?(Pre), Full.singleton_class < Ext
p Full.is_a?(Ext), Full.is_a?(Pre), Full.is_a?(Comparable), Full.singleton_class <=> Pre
# one module both extended and prepended
module Dual; def dual = [:dual, *super]; end
class Base2; def self.dual = [:base2]; end
class Sub2 < Base2
  extend Dual
  singleton_class.prepend Dual
  def self.dual = [:sub2, *super]
end
p Sub2.dual

# the hooks
$hooks = []
module Hook
  def self.included(base) = ($hooks << [:included, base])
  def self.prepended(base) = ($hooks << [:prepended, base])
  def self.extended(base) = ($hooks << [:extended, base])
end
class Hooked
  extend Hook
  class << self
    include Hook
    prepend Hook
  end
end
p $hooks

# several modules in one extend, and a module that extends itself
module First; def g = [:first, *super]; end
module Second; def g = [:second]; end
class Many; extend First, Second; end
p Many.g, Many.singleton_class.ancestors.take(3)
module Own
  extend self
  extend self
  def hi = :hi
end
p Own.hi, Own.singleton_class.ancestors.take(2)

# an include into a module after a class extended it
module Late; def late = :late; end
module Host; end
class Hosts; extend Host; end
module Host; include Late; end
p Hosts.late, Hosts.singleton_class.ancestors.take(3)

# the listings: with false, the methods of the singleton class alone
module Given; def given = 1; end
module Ahead; def ahead = 2; end
class Parent; def self.parent_m = 3; end
class Child < Parent
  def self.child_m = 4
  extend Given
  singleton_class.prepend Ahead
end
p Child.methods(false).sort, Child.singleton_methods(false).sort, Child.singleton_methods.sort
p Child.singleton_class.instance_methods(false).sort

# the singleton classes of the builtin classes
p Object.singleton_class.ancestors.take(4), Module.singleton_class.ancestors.take(3)

# an alias in the singleton class: the super in it goes on from the first
# method, to the builtin one too
class Counted
  def self.new(*)
    $made = $made.to_i + 1
    super
  end
end
class Counts < Counted
  class << self
    alias_method :build, :new
  end
end
Counts.build
p $made
module Aliased; def f = [:aliased, *super]; end
class AliasBase; def self.f = [:alias_base]; end
class AliasSub < AliasBase; extend Aliased; end
AliasSub.singleton_class.alias_method(:g, :f)
p AliasSub.f, AliasSub.g
# an alias in the singleton class of a module that extends itself: the
# method is one of the module, not a class method
module SelfTail; def f = [:self_tail]; end
module SelfExt
  include SelfTail
  extend self
  def f = [:self_ext, *super]
  class << self; alias_method :g, :f; end
end
p SelfExt.f, SelfExt.g
# defined?(super) in an alias asks for the first name
class Describes
  def self.inspect = [defined?(super), (super if defined?(super))]
  class << self; alias_method :describe, :inspect; end
end
p Describes.inspect, Describes.describe

# instance_method of a singleton class reads its entries
module Given2; def given2 = 1; end
class Takes2; def self.own2 = 2; end
Takes2.singleton_class.prepend(Given2)
p Takes2.singleton_class.instance_method(:given2).owner, Takes2.singleton_class.public_instance_method(:given2).name
p Takes2.singleton_class.instance_method(:own2).name
# the owner of a class method is the singleton class, and it binds to the
# class alone
own2 = Takes2.singleton_class.instance_method(:own2)
p own2.owner, Takes2.method(:own2).owner, own2.bind(Takes2).call
p((own2.bind(Takes2.new) rescue $!.class))
class TakesSub2 < Takes2; end
p own2.bind(TakesSub2).call, Takes2.method(:given2).owner

# a class method that private_class_method copies from an extended module
module VisTail; def f = [:vis_tail]; end
module VisExt; include VisTail; def f = [:vis_ext, *super]; end
class VisTakes; extend VisExt; private_class_method :f; end
p VisTakes.send(:f)
show { VisTakes.f }

# after the singleton classes, the methods that the program gives to Class
# and Module
class Class; def from_class = [:class, *super]; end
class Module; def from_class = [:module]; end
module Twice; def from_class = [:twice, *super]; end
class Reaches; extend Twice; end
class Class; include Twice; end
p Reaches.from_class
# a builtin method of Module comes before one of the program in Object
class Object; def name = :object_name; end
class Named; def self.name = [:named, super]; end
p Named.name
class Object; remove_method :name; end

# an undef in the singleton class stops the super
class Gone; def self.make = :own; end
class << Gone; undef_method :make; end
module AboveGone; def make = [:above, (super rescue $!.class), defined?(super)]; end
Gone.singleton_class.prepend(AboveGone)
p Gone.make

# a class under more than 128 superclasses
class DeepRoot; def self.deep = :deep; end
deep = DeepRoot
130.times { deep = Class.new(deep) }
far = Module.new
deep.extend(far)
p deep.deep, deep.is_a?(Class), deep.is_a?(Module), deep.is_a?(far)

# an object: its singleton class is as before
module ObjExt; def run = [:obj_ext, *super]; end
class ObjBase; def run = [:obj_base]; end
obj = ObjBase.new
obj.singleton_class.prepend ObjExt
obj.extend ObjExt
p obj.run, obj.singleton_class.ancestors.take(3).map { |c| c.singleton_class? ? :own : c }
