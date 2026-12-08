# An empty `{}` or `[]` pushed through a parameter into an Array of Floats
# (or of Integers, Strings, Symbols) widens the caller's Array, as any value
# of another kind does.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def keep(a)
    a << {} if ARGV.size > 99
    a.size
  end
  def run = keep(@buf)
end
p F.new.run

def kk(a)
  a << {} if ARGV.size > 99
  a.size
end
p kk([1.5])

def add(a)
  a.push({})
  a << []
  a
end
p add([1.5, 2.5])
p add([:s])
p add(%w[x])
