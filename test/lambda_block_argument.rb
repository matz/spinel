# lambda takes a block argument only where it is a lambda already: a Proc made
# from a block is refused, and proc and lambda with no block are too.
def attempt
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def named(&b) = lambda(&b)
def anonymous(&) = lambda(&)
def bare_lambda = lambda
def bare_proc = proc
def plus(x) = x + 1
def early = lambda(&proc { return 3 })

class Gives
  def initialize(callable) = @callable = callable
  def to_proc = @callable
end

class Own
  def lambda(&b) = b.call
  def run = lambda(&proc { 7 })
end

pr = proc { |x| x }
la = ->(x) { x * 2 }

attempt { lambda(&pr) }
attempt { lambda(&proc { 1 }) }
attempt { lambda(&proc { 1 }).call }
attempt { [1].map(&lambda(&proc { |x| x })) }
attempt { Kernel.lambda(&pr) }
attempt { Kernel.lambda(&proc { 1 }) }
attempt { send(:lambda, &proc { 1 }) }
attempt { named { 1 } }
attempt { anonymous { 1 } }
attempt { named(&pr) }
attempt { named }
attempt { early }
attempt { lambda(&[pr, 1][0]) }
attempt { lambda(&[2, 1][0]) }
attempt { lambda(&Gives.new(pr)) }

attempt { lambda(&la).equal?(la) }
attempt { lambda(&la).call(4) }
attempt { named(&la).lambda? }
attempt { anonymous(&la).call(5) }
attempt { lambda(&:upcase).call("a") }
attempt { lambda(&method(:plus)).call(2) }
attempt { lambda(&[la, 1][0]).call(6) }
attempt { lambda(&Gives.new(la)).call(7) }
attempt { lambda { |x| x }.lambda? }
attempt { proc(&pr).equal?(pr) }
attempt { proc(&la).lambda? }
attempt { proc(&proc { 1 }).call }
attempt { Own.new.run }

attempt { lambda }
attempt { proc }
attempt { lambda(&nil) }
attempt { proc(&nil) }
attempt { Kernel.lambda }
attempt { Kernel.proc }
attempt { bare_lambda { 1 } }
attempt { bare_proc { 1 } }
