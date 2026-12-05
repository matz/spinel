# instance_variable_get, _set and _defined? with a literal name in a
# module method a class extends, on a Class parameter and on self in a
# class method

module Store
  def remember
    instance_variable_defined?(:@_block) ? :again : (@_block = 1; :first)
  end

  def count
    instance_variable_set(:@_n, (instance_variable_get(:@_n) || 0) + 1)
  end
end

class Feature
  extend Store
end

class Other
  extend Store
end

class Plain
  include Store
end

p Feature.remember, Feature.remember, Other.remember
p Feature.count, Feature.count, Other.count
pl = Plain.new
p pl.remember, pl.remember, pl.count

class A
  @deps = [1]
end

class B
end

def deps?(klass) = klass.instance_variable_defined?(:@deps)
def deps(klass) = klass.instance_variable_get(:@deps)

p deps?(A), deps?(B), deps(A), deps(B)

class C
  def self.ready? = self.instance_variable_defined?(:@ready)
  def self.ready! = @ready = true
end
p C.ready?
C.ready!
p C.ready?

module Slot
  def put(v) = instance_variable_set(:@v, v)
  def got = instance_variable_get(:@v)
  def got? = instance_variable_defined?(:@v)
end

class Base
  extend Slot
end

class Sub < Base
end

p Sub.got?
Base.put(1)
Sub.put(2)
p Base.got, Sub.got, Sub.got?

# defined? of a reflective call is "method", whether the ivar is set
module Probe
  def probe = defined?(instance_variable_get(:@missing))
  def put = instance_variable_set(:@x, 1)
  def probe2 = defined?(instance_variable_get(:@x))
end
class ProbeHost
  extend Probe
end
p ProbeHost.probe
ProbeHost.put
p ProbeHost.probe2
