# A top-level def sent to an object whose class's subclass defines the name
# runs the subclass's method for an instance of it, the def for others.
def flags = "top"
class Base; end
class Ints < Base; def flags = [1, 2]; end

#: (Base?) -> void
def go(x)
  p x&.send([:flags, :itself][ARGV.size])
  p x.send(:flags)
  p x.__send__(:flags)
end
go(Ints.new)
go(Base.new)
