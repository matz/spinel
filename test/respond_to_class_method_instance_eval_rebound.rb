# self.respond_to? in an instance_eval block inside a class method asks the block's receiver,
# not the class method's own class.
class Object
  def respond_to?(n, *) = n == :zz ? :obj : super
end
class Own
  def respond_to?(n, *) = 7
end
class Probe
  def self.eval_in(o, n) = Own.new.instance_eval { self.respond_to?(n) }
  def self.ask(n) = self.respond_to?(n)
end
p Probe.eval_in(Own.new, :hi), Probe.ask(:zz), Probe.ask(:new)
