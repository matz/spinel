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
