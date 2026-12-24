# A name defined in a builtin class, or in a module mixed into one, and in
# Object or Kernel too, called on a value whose class only the run time knows.
class Exception
  def message = "own"
end
module Msg
  def message = "mod"
end
class Exception
  include Msg
end
module Kernel
  def message = "ker"
end
p [RuntimeError.new("boom"), 1][0].message

class Object
  def step(a) = ["obj", a]
end
module Steps
  def step(a) = ["mod", a]
end
class Range
  prepend Steps
end
class Range
  def step(a) = ["own", super]
end
p [(1..3), 9][0].step(5)

class Complex
  def rationalize = "own"
end
p [[1, 2], Complex(3, 4)][1].rationalize
module Kernel
  def rationalize = "ker"
end

module Kernel
  def zork(*a) = ["ker", a]
end
class Object
  def zork(a = 1) = ["obj", a]
end
class Time
  def zork(*a) = ["own", a]
end
p [Time.at(0), 9][0].zork

class Regexp
  def source = false
end
class Object
  def source = "k"
end
[/z/, 1].each { |x| p x.source }
