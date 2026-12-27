# a bare call in a method of a reopened exception class runs the subclass's method, as `self.name` does
class StandardError
  def helper(a = 0, b = 2) = "h#{a}#{b}"
  def go = helper
  def arg = helper(1)
  def blk = helper(3) { 1 }
  def each_one = [1].map { helper }
  def kept = secret
  def tag = label
  def info = detail
  private
  def secret = "s"
end
class Sub < StandardError
  private def helper(a = 0, b = 4) = "sub#{a}#{b}#{block_given?}"
end
class S1 < StandardError
  def helper(*) = "s1+" + super
end
class S2 < S1
  def helper(*) = "s2+" + super
end
class S3 < S2; end
module M
  def helper(*) = "m"
end
class Mixed < ArgumentError
  include M
end
class Read < KeyError
  attr_reader :label
  def initialize
    super("read")
    @label = "attr"
  end
  def detail = "d"
  alias secret detail
end
class StandardError
  def label = "none"
  def detail = "base"
end
[StandardError, Sub, S1, S2, S3, Mixed, Read, IOError].each do |k|
  e = k.new
  p [e.go, e.arg, e.blk, e.each_one, e.kept, e.tag, e.info]
end

class KeyError
  def run = step
  def step = "key"
end
class Deep < KeyError
  def step = "deep"
end
class Deeper < Deep; end
p Deeper.new.run, KeyError.new.run

# a name under `defined?` is left bare
class ZeroDivisionError
  def tag = :base
  def go = defined?(tag)
end
class Hidden < ZeroDivisionError
  protected def tag = "hidden"
end
p Hidden.new("z").go

# a subclass which hides its method by name, and an argument to one of Exception's own
class TypeError
  def tag = "b"
  def has = defined?(tag)
  def go = tag
  def message(a = 0) = "b"
  def say = message(1)
end
class Worded < TypeError
  def tag = "s0"
  protected :tag
  def message(a = 0) = "s0"
end
p TypeError.new("z").has, Worded.new("z").has, TypeError.new("z").go
p TypeError.new("z").say

# a name under `defined?` stays bare however a subclass hides it, and so does an argument to Exception's own
class EncodingError
  def mark = "b"
  def has = defined?(mark)
  def go = mark
  def cause(a = 1) = "b#{a}"
  def why = cause(2)
end
class Marked < EncodingError
  def mark = "s0"
  def cause(a = 1) = "s#{a}"
end
class Marked
  private(*%i[mark])
end
p EncodingError.new("z").has, Marked.new("z").has, EncodingError.new("z").go
p EncodingError.new("z").why

# a name Object or Kernel defines stays bare
class FiberError
  def dup = "b"
  def hash(a = 1) = "b#{a}"
  def go = dup
  def num = hash(2)
  def shown = display()
end
class Named < FiberError
  def dup = "s"
  def hash(a = 1) = "s#{a}"
end
p FiberError.new("z").go, FiberError.new("z").num
FiberError.new("z").shown
puts
