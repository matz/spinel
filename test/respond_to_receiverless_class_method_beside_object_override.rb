# A class method's receiverless respond_to? beside one the program gives
# Object, or a module Object includes, is that method's call, which need not
# answer true or false.
class Object
  def respond_to?(name, *) = name == :ext_zz ? :ext : 7
end
class Probe
  def self.ask(n) = respond_to?(n)
  def self.lit = respond_to?(:lit)
  def self.zz = respond_to?(:ext_zz)
end
class Obj2
  def self.k1 = respond_to?(:zz)
  def self.mine = 1
  def self.k4 = respond_to?(:mine)
  def self.k5 = respond_to?(:nope)
end
p Obj2.k1, Obj2.k4, Obj2.k5
p Probe.ask(:ask), Probe.lit, Probe.zz, Probe.respond_to?(:zz)
