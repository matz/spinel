# `method` on a boxed receiver, of a name an `include` sent as a call brings: NameError before the call has run,
# the module's method after it. Nothing else here asks about the names (a respond_to? or a public_method of one
# would), and the captures stand at the top level.
module Extra
  def extra = 1
end
module Other
  def other(x) = x * 2
end
class Base; end
class Sub < Base; end

x = [Base.new, 1][0]
s = [Sub.new, 1][0]
# `extra` is asked only after its include: a capture ahead of one keeps the cell, and hid the error
Base.include(Extra)
p x.method(:extra).call
p s.method(:extra).arity
# `other` is asked on both sides of its include
begin
  x.method(:other)
rescue NameError => e
  p e.class
end
Base.include(Other)
p x.method(:other).call(4)
p s.method(:other).call(5)

# an exception class, included into the same way
class Failure < StandardError; end
Failure.include(Extra)
begin
  raise Failure
rescue StandardError => e
  p e.method(:extra).call
end
