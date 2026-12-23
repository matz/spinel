# A call of a method no builtin value has, on a value no class of the program
# reaches: it never runs, and what it is assigned to is still another name of
# the Array it held.
class Route
  attr_reader :steps
  def initialize
    @steps = []
  end
end

def pick(routes, a)
  x = a
  routes.each { |r| x = r.steps }
  x
end

routes = []
shared = [1, 2]
y = pick(routes, shared)
p y.equal?(shared)
y << 3
p shared.size

# a method some builtin exception alone has keeps the builtin's answer
class Name
  def size = "big"
end
class Fit
  def error_char = Name.new
end
def size = :top
def conv
  "\u20ac".encode("US-ASCII")
rescue => e
  e
end
h = { 1 => Fit.new, 2 => conv }
r = h[ARGV.empty? ? 2 : 1].error_char
p r.size

# and one Process::Tms alone has
class Clock
  def stime = Name.new
end
def floor = :top
t = { 1 => Clock.new, 2 => Process.times }
q = t[ARGV.empty? ? 2 : 1].stime
p q.floor.is_a?(Integer)
