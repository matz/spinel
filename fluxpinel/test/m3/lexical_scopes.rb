# The lexical scopes of a place are the class bodies around it, not those
# of the first body of its class: `module A::B` has no body of A around
# it. A def, a block and a String of an eval keep the scopes of the place
# where they are written.

def try
  yield
rescue NameError => e
  e.message
end

TOP = :top

module Outer
  C = 7
  SHADOW = :outer

  module Inner
    SHADOW = :inner
    p Module.nesting, C, SHADOW

    def self.nested = [C, SHADOW, Module.nesting]
    BLOCK = -> { [C, Module.nesting] }
    define_method(:made) { C }
  end
end

# the same module by its path: Outer is not around the body
module Outer::Inner
  p Module.nesting, SHADOW, TOP
  p try { C }

  def self.by_path = try { C }
  def self.nesting_by_path = Module.nesting
  PATH_BLOCK = -> { try { C } }
  define_method(:made_by_path) { try { C } }
end

p Outer::Inner.nested, Outer::Inner.by_path, Outer::Inner.nesting_by_path
p Outer::Inner::BLOCK.call, Outer::Inner::PATH_BLOCK.call
obj = Object.new.extend(Outer::Inner)
p obj.made, obj.made_by_path

# a second body in the nest sees Outer again
module Outer
  module Inner
    p C
  end
end

# a String of class_eval: the class, then the scopes of the call
module Caller
  HERE = :caller
  def self.run(mod) = mod.class_eval("[try { HERE }, try { C }, SHADOW, Module.nesting]")
  def self.inst(obj) = obj.instance_eval("[try { HERE }, try { C }]")
end
p Caller.run(Outer::Inner)
p Outer::Inner.class_eval("[try { HERE }, try { C }, SHADOW, Module.nesting]")
p Caller.inst(Object.new)

# a String of eval has the scopes of its place
module Outer
  module Inner
    def self.evaluated = eval("[C, Module.nesting]")
  end
end
p Outer::Inner.evaluated

# class << self: the singleton class, then the scopes around
class Holder
  LIMIT = 3
  @@count = 1
  class << self
    p Module.nesting.size, LIMIT, @@count
    def limit = LIMIT
    def count = @@count
  end
end
p Holder.limit, Holder.count

# class << obj at two places: each body has the scopes of its place
thing = Object.new
module First
  WHERE = :first
  def self.open(o)
    class << o
      def where = WHERE
    end
  end
end
module Second
  WHERE = :second
  def self.open(o)
    class << o
      def where_again = WHERE
    end
  end
end
First.open(thing)
Second.open(thing)
p thing.where, thing.where_again

# a class of two nests: a method keeps the scopes of its own body
module Left
  SIDE = :left
  class ::Shared
    def left = SIDE
  end
end
module Right
  SIDE = :right
  class ::Shared
    def right = SIDE
  end
end
shared = Shared.new
p shared.left, shared.right

# Object as a scope: its constant comes before one of the scopes around
TOKEN = :object
class Plain; end
class Marked
  TOKEN = :marked
end
module Asker
  TOKEN = :asker
  def self.on_object = Object.new.instance_eval("[TOKEN, Module.nesting.size]")
  def self.on_plain = Plain.new.instance_eval("TOKEN")
  def self.on_marked = Marked.new.instance_eval("TOKEN")
  def self.in_plain = Plain.class_eval("[TOKEN, Module.nesting]")
  def self.in_object = Object.class_eval("[TOKEN, Module.nesting]")
end
p Asker.on_object, Asker.on_plain, Asker.on_marked, Asker.in_plain, Asker.in_object
module Around
  TOKEN = :around
  class ::Object
    p TOKEN, Module.nesting
  end
end

# a builtin class is a constant of Object, and a class body in a body of
# Object has Object as a scope
module Shadow
  String = :shadow
  def self.on_object = Object.new.instance_eval("String")
  def self.in_object = Object.class_eval("[String, Comparable]")
  def self.here = String
end
p Shadow.on_object, Shadow.in_object, Shadow.here
class Parent
  TOKEN = :parent
end
class ::Object
  class Child < Parent
    p TOKEN, Module.nesting
  end
end
