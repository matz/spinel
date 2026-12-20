# A reopened builtin exception whose initialize keeps the value of `super`
# builds: the value is the exception itself, held as the runtime's
# Exception, as `self` is there. It was typed as an instance of a class of
# the program's, whose C type is never declared.

class LoadError
  def initialize(m = nil) = x = super("LE[#{m}]")
end

class KeyError
  def initialize(m = nil)
    x = super("KE[#{m}]")
    @same = x.equal?(self)
  end
  def same = @same
end

p LoadError.new(1).message
begin
  raise LoadError, 2
rescue LoadError => e
  p e.message
end
k = KeyError.new(3)
p k.message, k.same
