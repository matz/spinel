# A class a `module Kernel` (or `class BasicObject`) body defines is the
# module's own constant: a bare read reaches it through Object's ancestors,
# also beside a class of the same leaf in another module.
begin
  Helper7n
rescue NameError => e
  puts "early: #{e.message}"
end
module Kernel
  class Helper7n; def hi = "kh"; end
  LIMIT7N = 7
end
class BasicObject
  class Probe7n; def hi = "bp"; end
end
module M7n
  class Helper7n; def hi = "mh"; end
  class Probe7n; def hi = "mp"; end
  def self.inner = [Helper7n.new.hi, Probe7n.new.hi]
  def self.limit = LIMIT7N
end
class User7n
  def both = [Helper7n.new.hi, Probe7n.new.hi, LIMIT7N]
  def self.k = Helper7n
end
p Helper7n.new.hi, M7n::Helper7n.new.hi
p Probe7n.new.hi, M7n::Probe7n.new.hi
p M7n.inner, M7n.limit, User7n.new.both, User7n.k
p Kernel::Helper7n.new.hi, Kernel::Helper7n, Helper7n.name, Helper7n.equal?(Kernel::Helper7n)
p defined?(Helper7n), defined?(Nope7n), Object.const_defined?(:Helper7n), Kernel.const_defined?(:Helper7n)
p Object.const_get(:Helper7n).new.hi, LIMIT7N
