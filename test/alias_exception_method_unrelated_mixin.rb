# An alias of an exception's own method is the builtin's where the modules mixed
# in do not give it, whatever another module of the program defines.
module Unused
  def message = "unused"
end
module Other
  def zip = 1
end
class E < StandardError
  include Other
  alias saved message
  def message = "own:" + saved
end
class C < StandardError
  include Comparable
  alias saved message
  def message = "c:" + saved
end
module Reads
  attr_reader :message
end
class R < StandardError
  include Reads
  alias saved message
  def message = "r"
end
module Deep
  include Unused
end
class D < StandardError
  include Deep
  alias saved message
  def message = "d:" + saved
end
class S < StandardError
end
S.send(:include, Unused)
class S
  alias saved message
  def message = "s:" + saved
end
p E.new("a").message, C.new("a").message, R.new("a").saved, D.new("a").message, S.new("a").message
