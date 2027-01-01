# An object's own define_singleton_method that an alias or a define_method makes, given a name every object has
class ByAlias
  def mine(name, &b) = [name, b.call]
  alias define_singleton_method mine
  def run = define_singleton_method(:to_s) { 7 }
end
class ByDefiner
  define_method(:define_singleton_method) { |name, &b| [name, b.call] }
  def run = define_singleton_method(:inspect) { 8 }
end
p ByAlias.new.run, ByDefiner.new.run
# from a module that a parent class includes through another
module Maker
  def mine(name, &b) = [name, b.call]
  alias define_singleton_method mine
end
module Outer; include Maker; end
class Parent; include Outer; end
class Child < Parent
  def run = define_singleton_method(:to_s) { 9 }
end
p Child.new.run
