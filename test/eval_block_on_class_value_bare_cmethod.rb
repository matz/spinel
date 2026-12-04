# instance_eval, instance_exec and class_eval with a block on a Class value
# that may be one of several classes: a receiverless call of a class method
# reaches the class's own, and a class-level instance variable read is the
# class's.
class K
  def self.cm = :cm
  @civ = :k
end
class L
  def self.cm = :lcm
  @civ = :l
end
module M
  def self.mm = :mm
end

[K, L].each { |c| p c.instance_eval { cm } }
c = [K, L][1]
p c.instance_eval { cm }
p c.instance_exec(1) { |x| [cm, x] }
c = [K, 1][0]
p c.instance_eval { cm }
k = [M, 1][0]
p k.instance_eval { mm }
[K, L].each { |c| p c.class_eval { cm } }
p [K, L].map { |q| q.instance_eval { [cm, @civ] } }

c = K
p c.instance_eval { @civ }
p c.class_eval { @civ }
p c.instance_exec { @civ }
p [K, 1][0].instance_eval { @civ }
def id(x) = x
p id(K).instance_eval { @civ }
p c.instance_eval { self.cm }

class Obj
  def initialize = @x = 5
  def om = :om
end
p [Obj.new, K][0].instance_eval { [@x, om] }
