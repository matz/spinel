# A boxed slot that may hold two subclasses of a BasicObject class or a
# value of another kind: a literal send raises for the blank slates, which
# have no #send or #public_send, and answers for nil and an Integer, which
# have Kernel's.
class Probe < BasicObject
end
class Volts < Probe
  def peak = 4
end
class Amps < Probe
  def peak = 5
end
def pick(k) = k == 1 ? Volts.new : Amps.new
n = ARGV.empty? ? nil : pick(ARGV.size)
p n.send(:inspect)
q = ARGV.empty? ? 6 : pick(ARGV.size)
p q.public_send(:succ)
r = ARGV.empty? ? pick(1) : 6
p((r.send(:peak) rescue :no_send))
s = ARGV.empty? ? pick(2) : nil
p((s.public_send(:peak) rescue :no_public_send))

# a block call in statement position, and a send of a send: the error names
# the send that runs first
class Walker < BasicObject
end
class Left < Walker
  def walk = yield(1)
end
class Right < Walker
  def walk = yield(2)
end
w = ARGV.empty? ? Left.new : Right.new
begin
  w.send(:walk) { |i| $stdout.puts i }
  p :ran
rescue NoMethodError => e
  p e.name
end
p((begin; w.send(:public_send, :walk); rescue NoMethodError => e; e.name; end))
p((begin; w.public_send(:send, :walk); rescue NoMethodError => e; e.name; end))
