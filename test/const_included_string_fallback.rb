# The included module wins only after the include, and only for the
# String it actually assigned. Exercise byte reads and object identity.
Y = "outside"
module Labels
  X = +"module" if ARGV.empty?
  Y = +"unused" unless ARGV.empty?
end
class Parent
  X = +"parent x"
  Y = +"parent y"
end
class Child < Parent; end
def lookup
  [Child::X, Child.const_get(:X)]
end
p lookup
p Child::X
p Child.const_get(:X)
class Child
  include Labels
  def self.read_y
    Y
  end
end
p lookup
p Child::X
p Child::Y
p Child.read_y
p Child.const_get(:X)
p Child.const_get(:Y)
p Child::X.equal?(Labels::X)
p Child::Y.equal?(Parent::Y)
Child.const_get(:X) << "!"
Child::Y << "?"
p Labels::X, Parent::X, Parent::Y
