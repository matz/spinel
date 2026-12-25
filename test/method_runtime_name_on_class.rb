# method with a name made at run time on a class value answers the
# builtin class methods (new, allocate) as with a literal name.
class Foo
  def self.make = :made
end
class Bar; end
name = :new
name = :allocate if ARGV.size > 99
p Foo.method(name).receiver.equal?(Foo)
p Foo.method(name).call.class
p Foo.method(name).owner
nm2 = [:make, :new][ARGV.size]
p Foo.method(nm2).call
p Bar.method(:new).arity
k = Class.new
p k.method(name).receiver.equal?(k)
class Holder
  def initialize = @k = Class.new
  def go(name) = p(@k.method(name).receiver.equal?(@k))
end
Holder.new.go(name)
begin
  Foo.method([:nope, 1][0])
rescue NameError => e
  p e.message
end
