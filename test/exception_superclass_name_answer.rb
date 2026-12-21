# A class under LoadError (also NoMemoryError, SystemCallError or
# SystemStackError) is no NameError. The class facts asked whether a
# superclass is a builtin class by its class flag, which those exception
# classes lack, so NotFound counted as a possible NameError, a rescued
# NameError's `name` answered any value, and `e.name.size` took Shelf's
# size: width returned a boxed value. infer-test checks it returns an
# Integer, for each of the four superclasses.
class NotFound < LoadError; end

class Shelf
  def initialize(n) = @n = n
  def size = Shelf.new(@n + 1)
  def n = @n
end

def width(e) = e.name.size + 1

begin
  raise NotFound, "no lib" if ARGV.size > 5
  Shelf.new(1).zork
rescue NotFound => e
  p e.message
rescue NameError => e
  p width(e)
end

begin
  raise NotFound, "no lib"
rescue LoadError => e
  p e.class, e.message
end

p Shelf.new(1).size.n
