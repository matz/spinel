# Only the host calls ExtTopDef's methods, once the program has loaded. A
# top-level def is Object's own, so x runs it ahead of Kernel's of the name;
# y runs the def the load left, and after remake the one that makes.
module Kernel
  def jay(*o) = nil
end
def jay(n) = n * 3
def kay(n) = n + 1
def make_kay
  def kay(n) = n * 100
end
module ExtTopDef
  # @rbs a0: Integer
  def self.x(a0)
    jay(a0)
  end
  # @rbs a0: Integer
  def self.y(a0)
    kay(a0)
  end
  # @rbs a0: Integer
  def self.remake(a0)
    make_kay
    a0
  end
end
