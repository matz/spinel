# A receiverless respond_to? in an instance_eval block takes the receiver's class: its own
# respond_to? answers, whatever it returns.
class Probe
  def respond_to?(n, *) = 7
end
class Asker
  def ask(n) = Probe.new.instance_eval { respond_to?(n) }
  def lit = Probe.new.instance_eval { respond_to?(:zz) }
end
p Asker.new.ask(:zz), Asker.new.lit
