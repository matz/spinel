# singleton_class with no receiver in a method of an object, and on a builtin value.
class Host
  def own = singleton_class
  def add = singleton_class.define_method(:added) { 7 }
  def names = singleton_class.instance_methods(false)
end
host = Host.new
p host.own.equal?(host.singleton_class), host.add, host.added, host.names, Host.new.names
class Own
  def singleton_class = :mine
  def go = singleton_class
end
p Own.new.go
p "s".dup.instance_eval { singleton_class.singleton_class? }
begin
  1.instance_eval { singleton_class }
rescue TypeError => e
  p e.message
end
class Ghost < BasicObject
  def go = singleton_class
  def method_missing(name, *) = name
end
p Ghost.new.go
module Shared
  def self.included(base) = base.extend(Kinds)
  module Kinds
    def kind = singleton_class.inspect
  end
end
class User; include Shared; end
p User.kind
p singleton_class.singleton_class?
