# self.respond_to? or a bare respond_to? in a class method is Module's own, and Class's, when
# the program gives one a respond_to?, ahead of Object's; the answer is typed by what it returns.
class Object
  def respond_to?(n, *) = n == :obj_zz
end
class Module
  def respond_to?(n, *) = n == :zz ? :module_answer : false
end
class Probe
  def self.ask(n) = self.respond_to?(n)
  def self.lit = self.respond_to?(:zz)
  def self.bare(n) = respond_to?(n)
end
p Probe.ask(:zz), Probe.lit, Probe.bare(:zz), Probe.ask(:obj_zz)
