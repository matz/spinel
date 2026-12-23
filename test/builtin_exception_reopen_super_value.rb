# In a reopened builtin exception, `super` in initialize answers the
# exception itself; a local holding that value is an Exception.
class LoadError
  def initialize(m = nil) = x = super("LE[#{m}]")
end

class ArgumentError
  def initialize(m = nil)
    x = super("AE[#{m}]")
    p [x.class, x.message, x.equal?(self)]
  end
end

begin
  raise LoadError, "z"
rescue LoadError => e
  p e.message
end

p ArgumentError.new("q").message
begin
  Integer("nope")
rescue ArgumentError => e
  p e.class
end
