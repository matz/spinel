# self.respond_to? in a class method is Class's own when the program gives Class a respond_to?,
# ahead of Object's, and the answer is typed by what it returns.
class Class
  def respond_to?(n, *) = n == :zz ? :class_answer : false
end
class Probe
  def self.ask(n) = self.respond_to?(n)
  def self.lit = self.respond_to?(:zz)
  def self.bare(n) = respond_to?(n)
end
p Probe.ask(:zz), Probe.lit, Probe.ask(:new), Probe.bare(:zz)
