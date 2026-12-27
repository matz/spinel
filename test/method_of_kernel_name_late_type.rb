# `x.method(:puts)` where x's class is known only once a parameter's is: the
# Method is the object's own puts, not Kernel's for what x looked like first.
class Out
  def puts(*a) = [:puts, a]
  def format(*a) = [:format, a]
  def rand(n) = [:rand, n]
end
def go(o)
  x = [o, 1][ARGV.size]
  [x.method(:puts).call, x.method(:format).call("a"), x.method(:rand).call(3)]
end
p go(Out.new)
[Out.new].each do |o|
  x = [o, "s"][ARGV.size]
  p x.method(:puts).call(1)
end
[Out.new].each { |o| p [o, 2.5][ARGV.size].method(:format).call }
def kept(o) = { k: o, n: 1 }[ARGV.empty? ? :k : :n].method(:puts)
p kept(Out.new).call(4)
def plain(o) = [o, 1][ARGV.size].method(:format)
p plain("text").call("%03d", 7)
p plain(5).call("%s", :sym)
