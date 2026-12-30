# A send reaches a class value's own method of the name, and Object's or the
# top level's for every other class: each arm of the dispatch over the classes
# raised NoMethodError for a class it does not name.
def top(x) = [:object, x]
def bare = :object
module Kernel
  def self.top(x) = [:kernel, x]
  def self.bare = :kernel
  def both(x, *rest, key: 1) = [:both, x, rest, key]
  module_function :both
end
class Plain; end
class Own
  def self.top(x) = [:own, x]
  def self.bare = 7
  def self.both(x, *rest, key: 2) = [:own_both, x, rest, key]
end
class Below < Own; end
class Instance
  def top(x) = [:instance, x]
end
module Mod
  def self.top(x) = [:mod, x]
end
class Blank < BasicObject; def hi = 1; end
Blank.new.hi
[Object, 3, Plain, Plain.new, Own, Own.new, Below, Below.new, Instance, Instance.new, Mod, Kernel, nil, "s", Comparable, 3.class, Blank].each do |r|
  p r.__send__(:top, "1.25"), r.__send__(:bare), r.send(:both, 1), r.send(:both, 1, 2, key: 3)
end
[Object, Own, 4].each { |r| p r.send(:top, 2) }
