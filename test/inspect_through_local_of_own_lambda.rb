# A local that may hold the program's own lambda's answer: a receiverless
# lambda call with a block names the program's method, not Kernel's, so
# the object it returns is one of the local's classes.
class R
  def initialize = @r = 1
end
def lambda(&b) = R.new
class Q
  def initialize = @q = 1
  def later = @s = 3
end
q = Q.new
puts q.inspect.sub(/0x\h+/, "X")
q.later
puts q.inspect.sub(/0x\h+/, "X")
q = lambda { 1 }
puts q.inspect.sub(/0x\h+/, "X")
q = proc { 2 } if ARGV.size > 99
