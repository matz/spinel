# A Class.new evaluated more than once whose block defines a method under a
# condition the run decides (an if or unless, a rescue clause): each
# evaluation still makes a class of its own.
def make = Class.new do
  def make() = 1 if ARGV.size > 99
  def k = :k
end
a = make
b = make
p a == b
p a.new.k
p a.new.respond_to?(:make)
x = (1..2).map { Class.new { def o() = 1 unless ARGV.size < 100 } }
p x[0] == x[1]
def made = Class.new do
  begin; rescue StandardError; def made() = method(:puts); end
  def v = 2
end
c = made
d = made
p c == d
p d.new.v
y = (1..2).map { Class.new { if ARGV.empty? then def w = :w else def w = :x end } }
p y[0] == y[1]
p y[1].new.w
