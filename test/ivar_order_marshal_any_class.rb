# Marshal.load can make an object of any class, a subclass-only one too:
# its ivars keep the order they were first assigned in
class Base
  def initialize(r) = (r ? (@b = 1; @a = 2) : (@a = 3; @b = 4))
end
class Kid < Base
end
d = Marshal.load(Marshal.dump(Kid.new(true)))
p d.class, d.instance_variables
e = Marshal.load(Marshal.dump(Kid.new(false)))
p e.instance_variables
