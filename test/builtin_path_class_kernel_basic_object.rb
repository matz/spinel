# A class under Kernel or BasicObject through a compact header (`module
# Kernel::Helper`, `class BasicObject::Probe`) is that module's or class's
# constant. Object's ancestors end every lookup at the two, so a bare read
# of the leaf finds it from the top level, a class or a module, unless a
# nearer scope or Object itself has the name; a class of the same leaf
# elsewhere is another class. The compiler used to refuse the collisions.

module Formatting
  LIMIT = 3
  module Kernel::Helper
    def self.call = "kernel helper"
    def self.limit = LIMIT
  end
  class Helper
    def call = "formatting helper"
  end
  def self.inner = Helper.new.call
end
puts Kernel::Helper.call, Kernel::Helper.limit
puts Formatting::Helper.new.call
puts Formatting.inner
p defined?(Helper)
puts Helper.call
class Foo; def k = Helper.call; end
puts Foo.new.k
module Other; def self.k = Helper.call; end
puts Other.k
p Object.const_defined?(:Helper), Kernel.const_defined?(:Helper), Formatting.const_defined?(:Helper)
p Kernel::Helper.name, Formatting::Helper.name, Helper.name
p Object.const_get(:Helper).call, Formatting.const_get(:Helper).new.call

class BasicObject::Probe
  def w = :bo
end
module M2
  class Probe
    def w = :m2
  end
  def self.own = Probe.new.w
end
p defined?(Probe), Probe.new.w, M2.own, M2::Probe.new.w, BasicObject::Probe.name
class Bare < BasicObject
  def w = Probe.new.w
end
p Bare.new.w
module Other; def self.pr = Probe.new.w; end
p Other.pr
p Object.const_defined?(:Probe), BasicObject.const_defined?(:Probe), Integer.const_defined?(:Probe)

# a top-level class of the leaf after the header
module Kernel::Late; def self.w = :kernel_late; end
class Late; def w = :top_late; end
p Kernel::Late.w, Late.new.w, Late.name, Late.equal?(Kernel::Late)
p Comparable.const_defined?(:Probe), Foo.const_defined?(:Probe), Foo.const_get(:Helper).call, Integer.const_get(:Probe).new.w
p Foo.const_defined?(:Probe, false), Kernel.const_defined?(:Probe), BasicObject.const_defined?(:Helper)
p Late.new.w, Object.const_get(:Late).name, Kernel.const_get(:Late).name, Integer.const_get(:Late).name
p (Kernel::Missing rescue :missing), (BasicObject::Late rescue :bo_missing)
o = Kernel::Helper
p o == Helper, Probe === Probe.new, BasicObject::Probe.new.is_a?(Probe), M2::Probe.new.is_a?(Probe)
p [Helper, Probe, M2::Probe, Late, Kernel::Late].map(&:name)
class Object
  def probe_w = Probe.new.w
end
module Kernel
  def helper_call = Helper.call
  def late_w = Late.w
end
p 1.probe_w, 1.helper_call, 1.late_w
class BasicObject::Probe
  def again = :again
end
p Probe.new.again
