# A class below BasicObject reaches BasicObject's constants (`class
# BasicObject::Probe`) but not Kernel's (`module Kernel::Helper`): a bare
# read, const_defined? and const_get answer as in CRuby.

module Kernel::Helper
  def self.call = "kernel helper"
end
class BasicObject::Probe
  def w = :bo
end
class Bare < BasicObject
  def w = Probe.new.w
  def h = Helper.call
  def self.cd = [const_defined?(:Probe), const_defined?(:Helper)]
end
p Bare.new.w
p Bare.const_defined?(:Probe), Bare.const_defined?(:Helper), Bare.cd
p(begin; Bare.new.h; rescue NameError => e; e.message; end)
p(begin; Bare.const_get(:Helper); rescue NameError => e; e.message; end)
p Bare.const_get(:Probe).name
x = [Integer, Bare, Kernel, Comparable][ARGV.size]
p x.const_defined?(:Helper), x.const_defined?(:Probe), x.const_get(:Helper).name
