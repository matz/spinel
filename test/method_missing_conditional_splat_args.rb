# A send of a run-time name with a splat, answered by a method_missing defined
# under an `if`: what the splat holds goes with it. (It arrived empty.)
class Log
  def real(*args) = [:real, args]
  if ARGV.empty?
    def method_missing(name, *args, **opts, &blk) = [name, args, opts, blk&.call]
  end
end

def pass(name, *args) = Log.new.__send__(name, *args)
def tail(name, *args) = Log.new.__send__(name, *args, 0)
def head(name, *args) = Log.new.send(name, 0, *args)
def two(name, a, b) = Log.new.public_send(name, *a, *b)
def all(name, *args, **opts, &blk) = Log.new.__send__(name, *args, **opts, &blk)

p pass(:lent, 1, 2), pass(:lent), pass(:real, 3)
p tail(:lent, 1, 2), tail(:lent), tail(:real, 3)
p head(:lent, 1, 2), head(:real)
p two(:lent, [1], [2, 3]), two(:real, [], [4])
p all(:lent, 1, k: 2) { 3 }, all(:lent), all(:real, 5)

# The operands run once, in order.
def show(x)
  puts "arg #{x}"
  x
end

def run(name) = Log.new.__send__(name, show(1), *[show(2)], k: show(3))

p run(:lent), run(:other)

# One that sends to another object of its class.
class Grow
  if ARGV.empty?
    def method_missing(name, *args)
      args.size > 2 ? args : Grow.new.__send__(name, *args, args.size)
    end
  end
end

p Grow.new.lent(7)
