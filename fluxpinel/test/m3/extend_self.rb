# extend with no receiver in a method of an object, also with a splat and on a builtin value.
module X
  def self.extended(object) = puts("extended #{object.class}")
  def hi = 1
end
module Y; def hey = 2; end
class Plain
  def one = extend(X)
  def list(mods) = extend(*mods)
  def none = extend
  def bad = extend(Plain)
end
class Rel
  include Enumerable
  def each = nil
  def list(mods) = extend(*mods)
end
class Own
  def extend(*mods) = mods.size
  def go = extend(X, Y)
end
class Ghost < BasicObject
  def go = extend(::X)
  def method_missing(name, *) = name
end
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, "0x")}"
end
t { Plain.new.one.hi }
t { object = Plain.new; object.list([X, Y]).equal?(object) && [object.hi, object.hey] }
t { Rel.new.list([Y]).hey }
t { Plain.new.none }
t { Plain.new.bad }
t { Own.new.go }
t { Ghost.new.go }
t { Plain.new.freeze.one }
t { "s".dup.instance_eval { extend(Y) }.hey }
t { 1.instance_eval { extend(Y) } }
t { Struct.new(:a).new(1).instance_eval { extend(*[Y]) }.hey }
