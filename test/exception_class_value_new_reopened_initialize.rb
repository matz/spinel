# `new` on a Class value holding a builtin exception class runs the
# initialize a reopening of an ancestor (or of the class itself) defines,
# with the arguments the call gives, as the constant's own `new` does.
class StandardError
  def initialize(msg = self.class.name, *rest)
    super("S[#{msg.inspect}#{rest.inspect}]")
  end
end
class KeyError
  def initialize(a, b = :b)
    super("K[#{a.inspect},#{b.inspect}]")
  end
end

k = StopIteration
k = nil if ARGV.size > 99
p k.new("s").message
p StopIteration.new("s").message

k = KeyError
k = StandardError if ARGV.size > 99
p k.new("s").message
p k.new(42).message
k = StandardError
k = nil if ARGV.size > 99
p k.new(42).message
p StopIteration.new("t").message

[StopIteration, KeyError, ArgumentError, StandardError].each do |c|
  p c.new(1).message
  begin
    p c.new(1, 2).message
  rescue ArgumentError => e
    p [:arg, e.message]
  end
  begin
    p c.new.message
  rescue ArgumentError => e
    p [:arg, e.message]
  end
end

k = ZeroDivisionError
k = RangeError if ARGV.size > 99
e = k.new(nil)
p e.class, e.message
k = Interrupt
k = StandardError if ARGV.size > 99
p k.new("i").message
