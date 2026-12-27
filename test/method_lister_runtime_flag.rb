# A lister of methods whose inherit flag the run decides answers as with
# the flag written out, the flag evaluated once.
class X
  def a = 1
  protected def b = 2
  private def c = 3
  def self.s = 4
end
$log = []
def fl(v) = ($log << v; v)

x = false
x = nil if ARGV.size > 99
p X.protected_instance_methods(x)
p X.instance_methods(fl(false)).sort
p X.private_instance_methods(fl(nil))
p X.public_instance_methods(fl(false))
p X.singleton_methods(fl(false))
p X.instance_methods(fl(1)).include?(:object_id)
p $log

k = [X, 5][0]
p k.protected_instance_methods(x)
p k.public_instance_methods(fl(false))

class Box
  def initialize(v) = @v = v
  def v = @v
end
p X.public_instance_methods(Box.new(false).v)

o = X.new
def o.z = 9
p o.singleton_methods(fl(true))
p o.methods(fl(false))
p o.public_methods(fl(false)).include?(:z)
