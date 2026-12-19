# A Method held in a local, passed as the block of class_eval and its kin,
# runs with its own self and takes the eval's receiver (or the exec's
# arguments) as its argument.
module Installer
  def self.install(k) = "into #{k}"
  def self.pair(a, b) = [a, b]
end

class Host; end

m = Installer.method(:install)
p Host.class_eval(&m)
p Host.instance_eval(&m)
p Host.module_eval(&m)
p Host.instance_exec(5, &m)

two = Installer.method(:pair)
p Host.class_exec(1, 2, &two)

h = 3.method(:+)
p 4.instance_exec(10, &h)
