# A public top-level def, or a private one a send reaches, runs on any receiver
# with that receiver as self: its instance variables, not main's.
public def get_foo
  @foo
end
def foo = @foo
@foo = 1
p String.new.get_foo
p "s".send(:foo)
p get_foo, foo
def self.mine = foo
p mine, proc { foo }.call
