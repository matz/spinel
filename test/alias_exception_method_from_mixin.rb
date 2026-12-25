# An alias in an exception class of a method a module gives takes the module's,
# and one of the builtin's own has no source location.
module Arg
  def message(x) = x
end
class TakesArg < StandardError
  include Arg
  alias saved message
end
module Tag
  def message = "m:" + super
end
class Included < StandardError
  include Tag
  alias saved message
  def message = "own"
end
class Prepended < StandardError
  prepend Tag
  alias saved message
end
p TakesArg.new.saved("x")
p Included.new("a").saved, Included.new("a").message, Prepended.new("a").saved
module M
  def message = "m"
end
module Other
  def zip = 1
end
class E < StandardError
  include Other
  alias saved zip
  alias kept to_s
  def to_s = "own:" + kept
end
class F < StandardError
  alias saved message
  def message = "f:" + saved
end
class G < StandardError
end
G.include M
class G
  alias saved message
end
class Base < StandardError
  include M
end
class H < Base
  alias saved message
  def message = "h:" + saved
end
def t
  p yield
rescue StandardError => e
  puts e.class, e.message
end
t { E.new("a").to_s }
t { F.new("a").message }
t { G.new("a").saved }
t { H.new("a").message }
t { F.instance_method(:saved).source_location }
t { F.instance_method(:saved).original_name }
# a def in a class above a reader's owner is behind the reader
class Exception
  def status = 99
end
class Plain < RuntimeError
  alias saved status
  def status = 1
end
class SystemExit
  def status = 5
end
class Exit < SystemExit
  alias saved status
  def status = 2
end
p Plain.new.saved, Exit.new(7).saved
