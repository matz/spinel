# `super` from an own method named as a function of Kernel's that takes a block or reads the caller's frame.
class Base
  def make = proc { |x| x * 2 }.call(4)

  def strict
    lambda { 1 }.call
  rescue ArgumentError => e
    e.message
  end

  def later
    at_exit { puts "exit #{self.class}" }
    nil
  end

  def given = block_given?
  def callers = caller.is_a?(Array)
end

class Own < Base
  def proc(&b)
    puts "own proc"
    super
  end

  def lambda(&b)
    super
  end

  def at_exit
    puts "own at_exit"
    super
  end

  def block_given? = super

  def caller(*a)
    puts "own caller"
    super
  end

  def asks = [block_given?, block_given? { 1 }]

  def none
    at_exit
  rescue ArgumentError => e
    e.message
  end
end

[Base.new, Own.new].each do |o|
  p o.make, o.strict, o.given, o.callers
  o.later
end
p Base.new.given { 1 }, Own.new.given { 1 }, Own.new.asks, Own.new.none

# a super with a block of its own
class Literal
  def proc = super { |x| x * 3 }
  def lambda = super { |x| x * 5 }
  def go = [proc.call(2), lambda.call(2), lambda.lambda?]
end
p Literal.new.go

# a class's own `def self.lambda`, for the class and for one below it
class Maker
  def self.go = lambda { 4 }
  def self.run = proc { 6 }
end
class Counted < Maker
  def self.lambda(*a) = 5

  def self.proc(&b)
    puts "own self.proc"
    super
  end
end
p Maker.go.call, Counted.go, Maker.run.call, Counted.run.call

# a super with arguments, which are evaluated and counted ahead of the block
class Counting
  def proc(*a, &b) = super
  def lambda(&b) = super(puts("arg"), *[1, 2])
  def at_exit(&b) = super(**{}, &b)
  def self.proc = super(puts("self arg"), k: 1) { 2 }
  def self.at_exit(&b) = super(raise("in an argument"))
end

def message
  yield.call
rescue => e
  e.message
end
c = Counting.new
p message { c.proc }, message { c.proc { 3 } }, message { c.proc(1, 2) }, message { c.proc(1) { 3 } }
p message { c.lambda }, message { c.lambda { 3 } }, message { c.at_exit { 3 } }
p message { Counting.proc }, message { Counting.at_exit }, message { Counting.at_exit { 3 } }

# the error is Kernel's where the class has an ArgumentError of its own
class Held
  class ArgumentError < StandardError; end
  def proc(&b) = super(&b)
  def lambda(&) = super(&)
end
def raised
  yield.call
rescue ArgumentError => e
  "#{e.class}: #{e.message}"
end
puts raised { Held.new.proc }, raised { Held.new.proc { 4 } }, raised { Held.new.lambda }

# a Symbol in a constant, in a method the program defines again
NAME = :to_s
class Again
  def proc(&b) = super(&NAME)
  def lambda(&b) = [1].map { super(&NAME) }
end
p Again.new.proc.call(1), Again.new.lambda[0].call(2)
class Again
  def proc(&b) = :again
  def lambda(&b) = super(&b)
end
p Again.new.proc, Again.new.lambda(&:to_s).call(3)
