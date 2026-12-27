# A held builtin class: the keywords a block takes, the arguments run ahead of a raise, a receiver an argument writes,
# and a class the program reopens or shadows in a module.
class Thread; end
class Fiber; end
module Shadow
  class Regexp; end
end

def spawn_kw(k) = k.new(k: 2) { |a, k:| [a, k] }.value
def spawn_with(k, &b) = k.new(k: 2, &b).value
p spawn_kw(Thread)
p spawn_with(Thread) { |a, k:| [a, k] }
pair = proc { |a, k: 1| [a, k] }
p Thread.new(k: 2, &pair).value
p Fiber.new(&pair).resume(3, k: 4), Fiber.new(&pair).resume({ k: 4 })

def timed(k) = k.compile((puts "source"; "a"), timeout: Integer("z"))
p((timed(Regexp) rescue $!.class))

class Held
  @@k = String
  def self.at_zero = @@k.at(1 / 0)
end
p((Held.at_zero rescue $!.class))

class Clock
  def self.at(x) = [:clock, x]
end
$k = Clock
p $k.at($k = String)
$k = Time
p $k.at(($k = String; 0)).to_i

def shared(k)
  x = 0
  t = k.new { x += 1 }
  yield t
  p x
end
shared(Thread, &:join)
shared(Fiber, &:resume)

def pattern(k) = k.compile("a+")
p pattern(::Regexp)

# a count Kernel's function does not take, and two splats of a class without the method: the arguments run first
def held_load(k) = k.load((puts "path"; "x"), (puts "wrap"; false), (puts "more"; 0))
begin
  held_load(Kernel)
rescue ArgumentError => e
  p e.message
end
$held_string = String
begin
  $held_string.at(*(puts "first"; [0]), *(puts "second"; []))
rescue NoMethodError => e
  p e.message
end

# a Thread made by the class of the running one
def held_make(k) = k.new { 7 }
def held_joined(x) = x.join
p held_joined(held_make(Thread.current.class)).class, held_joined(["a", "b"])
