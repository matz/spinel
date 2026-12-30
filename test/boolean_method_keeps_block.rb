# A method of true or false that keeps its block (`&b`) without yielding: called
# without a block it raised NoMethodError, and with `&pr` as well.
class TrueClass
  def shout(*a, &b) = "t#{a.size} #{b ? b.call(1) : "none"}"
end
class FalseClass
  def shout(*a, &b) = "f#{a.size} #{b ? b.call(1) : "none"}"
end
def hand_on(v, *rest, &b) = v.shout(*rest, &b)
puts true.shout, false.shout(1), true.shout { |x| x + 1 }
pr = proc { |x| x * 5 }
puts true.shout(&pr), false.shout(1, 2, &:succ), false.shout(&nil)
puts hand_on(true), hand_on(false, 3) { |x| x - 1 }, hand_on(ARGV.empty?)
big = ARGV.size > 5
puts big.shout, big.shout(1) { |x| x.to_s * 3 }
[true, false].each { |v| puts v.shout, v.shout(7, &pr) }
class TrueClass
  def only(&b) = b ? b.call : :no_block
end
p true.only, true.only { 3 }
begin
  p big.only
rescue NoMethodError => e
  puts e.message
end
class TrueClass
  def choose(a, &b) = b ? b.call(a) : a
end
class FalseClass
  def choose(a, &b) = b ? b.call(a) : a
end
def receiver = (puts "receiver"; ARGV.empty?)
def argument = (puts "argument"; 3)
def callback = (puts "block"; proc { |x| x + 1 })
p receiver.choose(argument, &callback)
