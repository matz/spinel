Row = Struct.new(:value)
def Row.method_missing(name, *args) = [:row, name, args]

class Child < Row
  def self.method_missing(name, *args) = [:child, name, args]
end

def Row.saved(n) = [:previous, n]
class << Row
  private :[]
  alias saved []
end

# The constructor is inaccessible to both outside callers throughout.
# Preserve the receiver even when only the subclass reaches one site.
def lookup(k) = p k.saved(1)
def child_lookup(k) = p k.public_send(:saved, 2)

lookup(Row)
lookup(Child)
child_lookup(Child)
class << Row
  protected :saved
end
lookup(Row)
lookup(Child)
child_lookup(Child)

# A site reached only after the final change has the same hook.
def after_change(k) = p k.saved(3)
after_change(Child)
