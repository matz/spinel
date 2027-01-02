require_relative "objhash"
class Key
  def initialize(code) = @code = code
  def hash = @code
end

class Code
  def to_int = 33
end

class PrivateCode
  private def to_int = 35
end

class BadCode
  def to_int = "wrong"
end

["word", :sym, 42].each do |obj|
  p ObjHash.code(obj) == obj.hash
end
[nil, [1, 2]].each do |obj|
  code = ObjHash.code(obj)
  p code == ObjHash.code(obj) && code.bit_length <= 62
end
values = [
  42, -1, 4611686018427387904, 18446744073709551623, -36893488147419103236,
  nil, false, "s", Code.new, BadCode.new,
  PrivateCode.new,
]
values.each do |value|
  begin
    p ObjHash.code(Key.new(value))
  rescue TypeError => e
    puts e.message
  end
end
# a to_int behind a respond_to? that takes one argument, and on a BasicObject
class OneArg
  def to_int = 36
  def respond_to?(name) = name == :to_int
end
class OneArgNo
  def to_int = 37
  def respond_to?(name) = false
end
class BareCode < BasicObject
  def to_int = 38
end
class BareOneArg < BasicObject
  def to_int = 39
  def respond_to?(name) = name == :to_int
end
class BareNone < BasicObject
end
[OneArg.new, OneArgNo.new, BareCode.new, BareOneArg.new, BareNone.new].each do |value|
  begin
    p ObjHash.code(Key.new(value))
  rescue TypeError => e
    puts e.message
  end
end
# a private to_int and a private hook on a BasicObject, an ArgumentError of the
# hook's own, and zero
class BarePrivate < BasicObject
  private def to_int = 40
end
class BarePrivateNo < BasicObject
  def to_int = 41
  private def respond_to?(name, all = false) = false
end
class Raises
  def to_int = 42
  def respond_to?(name, all = false)
    return super unless name == :to_int
    raise ArgumentError, "wrong number of arguments (given 2, expected 1)"
  end
end
class Zero
  def to_int = 0
end
[BarePrivate.new, BarePrivateNo.new, Raises.new, 0, Zero.new].each do |value|
  begin
    p ObjHash.code(Key.new(value))
  rescue TypeError, ArgumentError => e
    puts e.message
  end
end
