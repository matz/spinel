# Object's own method bound to self, given the keyword rest of the method that wraps it.
class Each
  [:to_s, :==, :hash].each do |n|
    old = instance_method(n)
    define_method(n) { |*args, **kw| r = old.bind_call(self, *args, **kw); n == :to_s ? r[0, 6] : r }
  end
end
class Below < Each; end
x = Each.new
puts x.to_s, Below.new.to_s
p x == x, x == 1, x.hash == x.hash
def message
  yield
rescue ArgumentError => e
  puts e.message
end
message { x.to_s(1) }
message { x.to_s(a: 1) }
message { x.to_s(1, a: 1) }
p x.==(a: 1)

# without a rest
class Alone
  old = instance_method(:to_s)
  define_method(:to_s) { |**kw| old.bind_call(self, **kw)[0, 7] }
end
puts Alone.new.to_s
message { Alone.new.to_s(a: 1) }
class Beside
  old = instance_method(:==)
  define_method(:==) { |o, **kw| old.bind_call(self, o, **kw) }
end
y = Beside.new
p y == y, y == 3
message { y.==(1, a: 2) }

# by bind and call, from a constant
class Held
  OLD = instance_method(:==)
  def ==(*args, **kw) = OLD.bind(self).call(*args, **kw)
end
z = Held.new
p z == z, z == 2

# made by a class macro
class Traced
  def self.trace(n)
    old = instance_method(n)
    define_method(n) do |*args, **opts|
      puts "call #{n}"
      old.bind_call(self, *args, **opts)
    end
  end
  trace :frozen?
end
p Traced.new.frozen?

# one that takes keywords
class Copied
  old = instance_method(:clone)
  define_method(:clone) { |*args, **kw| old.bind_call(self, *args, **kw) }
end
p Copied.new.clone.class, Copied.new.freeze.clone(freeze: false).frozen?

# beside an argument that fills the keywords
class Fills
  OLD = Object.instance_method(:equal?)
  def run(**kw) = OLD.bind_call(self, (kw[:a] = 1; self), **kw)
  def held(other, **kw)
    @o = other
    OLD.bind_call(self, @o, **kw)
  end
end
w = Fills.new
p w.held(w), w.held(1)
message { w.run }
# the Hash handed on is a copy
class Stores
  OLD = Object.instance_method(:instance_variable_set)
  def run(**kw)
    OLD.bind_call(self, :@value, **kw)
    kw[:later] = 42
    [@value, kw]
  end
end
p Stores.new.run(a: 1)
