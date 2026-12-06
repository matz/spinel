# A class of the program with a method named like a builtin (to_h, take,
# instance_eval, instance_variable_defined?, map!, collect!) leaves the
# builtin of that name running as it does on other receivers.

class Report
  def to_h = {report: 1}
end

class Hook
  def method_missing(n, *a) = [:mm, n]
end

class Page
  def take(n) = [:page, n]
end

class Sandbox
  def instance_eval(*) = :sandbox
end

class Proxy
  def instance_variable_defined?(n) = :proxy
end

class Other
  def map! = :other_map
  def collect! = :other_collect
end

# to_h with a one-parameter block on a boxed Hash takes the key
h = [{a: 1, b: 2}, 1][0]
p h.to_h { |x| [x, 1] }
p h.to_h { |k, v| [v, k] }
p [[3, 4], 1][0].to_h { |x| [x, x * 2] }
p Report.new.to_h

# take through a forwarder of *a and &b
def tk(o, *a, &b) = o.take(*a, &b)
def tk2(o, *a) = o.take(*a)
p tk([5, 6, 7], 2)
p tk(Hook.new, 2)
p tk(Page.new, 1)
p tk2([5, 6, 7], 1)
p tk2(Hook.new, 3)

# instance_eval with a block on a Class value of several classes
class K
  def self.cm = :cm
  @civ = :k
end
class L
  def self.cm = :lcm
end
[K, L].each { |c| p c.instance_eval { cm } }
c = K
p c.instance_eval { @civ }
p Sandbox.new.instance_eval { 1 }

# instance_variable_defined? in a module method a class extends
module Store
  def remember = instance_variable_defined?(:@b) ? :again : (@b = 1; :first)
end
class Feature
  extend Store
end
p Feature.remember
p Feature.remember
p Proxy.new.instance_variable_defined?(:@x)

# map! and collect! on an Array is_a? narrows out of a box
def conv(v)
  v.map! { |e| e.is_a?(Integer) ? e + 1 : e } if v.is_a?(Array)
  v
end
def conv2(v)
  v.collect! { |e| [e] } if v.is_a?(Array)
  v
end
p conv([1, [2]])
p conv(3)
p conv2([1, [2]])
p conv2("s")
p Other.new.map!
p Other.new.collect!
