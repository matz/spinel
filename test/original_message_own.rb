# a method of the program's own by the name keeps its own type and wins over
# the builtin one
class StandardError
  def original_message = :se
end
class Own < StandardError
end
class Counted < KeyError
  attr_reader :original_message

  def initialize(m)
    super
    @original_message = 5
  end
end
e = Own.new("m")
p e.original_message
def t
  p yield
rescue NameError, ArgumentError => x
  p x.class
end
t { e.original_message }
p Counted.new("m").original_message, KeyError.new("k").original_message

# the second argument of respond_to? on an exception
a = ArgumentError.new("a")
p a.respond_to?(:original_message), a.respond_to?(:original_message, false)
class Quiet < RuntimeError
  private def detail = 1
end
class KeyError
  def detail = 2
end
def q(e, all)
  raise e
rescue Exception => z
  [z.respond_to?(:detail), z.respond_to?(:detail, all), z.respond_to?(:detail, true)]
end
p q(Quiet.new, false), q(Quiet.new, true), q(KeyError.new("k"), true), q(ArgumentError.new("a"), true)

# ...where the class's own private method hides a public one of a reopening,
# and a wrong argument count raises on a program's exception class
class Sealed < StandardError
  private def detail = 3
end
def s
  raise Sealed
rescue Exception => z
  p z.respond_to?(:detail, false)
end
s
class Missing < LoadError; end
def u
  raise Missing, "m"
rescue Exception => z
  p((z.original_message(1) rescue $!.class))
end
u

# ...and an undef below a reopening keeps the reopening's method away
class StandardError
  def zork(a = 0) = [message, a]
end
class Gone < StandardError
  undef zork
end
class Further < Gone; end
[Gone, Further, StandardError].each do |k|
  raise k, "m"
rescue StandardError => e
  p((e.zork rescue $!.class))
end
