# A `def` of a top-level method in another top-level method's body
# replaces the method only once that body runs: calls before it, and
# every call when the body never runs, reach the first definition.

def greet = "old"
def swap = (def greet = "new")
def show = greet

p greet
p method(:greet).call
p send(:greet)
p show
swap if ARGV.empty?
p greet
p show

# never run: the first definition stays
def ints(a) = a + 1
def never
  if ARGV.size > 99 then def ints(a0) = nil end
  3
end
never
p ints(1)
p ints(1) + 2

# the new version answers another type once run
def val(x) = x * 2
def flip(t)
  if t
    def val(x) = x.to_s + "!"
  end
end
p val(3)
flip(ARGV.size > 5)
p val(3)
flip(true)
p val(3)

# a lambda's def, and a class's method calling the top-level one
def hello = "hello"
redefine = -> { def hello = "bonjour" }
class Caller
  def go = hello
end
p Caller.new.go
redefine.call
p Caller.new.go

# in a loop, the call after the body runs sees the new version
def num(n) = n
def renum = (def num(n) = n.to_s * 2)
3.times do |i|
  p num(i)
  renum if i == 1
end
