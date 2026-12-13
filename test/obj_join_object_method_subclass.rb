# Two subclasses of one class where one defines a method its class answers
# only from Object or Kernel (nil?, initialize_copy for dup, one the program
# adds to Object or Kernel) or from a builtin class above it (an
# exception's detailed_message, backtrace): a slot that sees both keeps
# each object's own answer.

# nil?: a subclass's own
class Model
  def initialize(w) = @w = w
  attr_reader :w
end
class Ghost < Model
  def nil? = true
end
class Solid < Model; end
def mk(i) = i.even? ? Ghost.new(i + 2) : Solid.new(i + 3)
p mk(0).nil?, mk(1).nil?

# initialize_copy: dup runs a subclass's own
class Doc
  def initialize(w) = @w = w
  attr_reader :w
end
class Draft < Doc
  def initialize_copy(o) = (@copied = true)
  def copied = @copied
end
class Final < Doc; end
def doc(i) = i.even? ? Draft.new(i + 2) : Final.new(i + 3)
d = doc(0).dup
p d.copied, d.class
c = doc(1).clone
p c.class, c.w

# a method the program adds to Object and to Kernel, one subclass's own
class Object
  def describe = "object"
end
module Kernel
  def tag = "kernel"
end
class Shape
  def initialize(w) = @w = w
end
class Square < Shape
  def describe = "square"
  def tag = "sq"
end
class Blob < Shape; end
def shape(i) = i.even? ? Square.new(i) : Blob.new(i)
puts shape(0).describe, shape(1).describe, shape(0).tag, shape(1).tag

# an exception's detailed_message and backtrace, one subclass's own
class AppError < StandardError; end
class Loud < AppError
  def detailed_message(**) = "loud detail"
  def backtrace = ["loud"]
end
class Quiet < AppError; end
def err(i) = i.even? ? Loud.new("one") : Quiet.new("two")
puts err(0).detailed_message, err(1).detailed_message
p err(0).backtrace, err(1).backtrace
