# Class bodies' macros that replace a method of their own class, beside sends
# that forward any name: the class keeps its own method.
class Base
  def self.max(n)
    define_method(:limit) { n }
  end
  def self.tag(s)
    define_method(:label) { "#{s} #{limit}" }
  end
  def limit = 1
  def label = "base"
end
class Small < Base
  max 3
  tag "small"
end
class Tiny < Small
  max 0
end
class Plain < Base; end

class Proxy
  def initialize(b) = @b = b
  def respond_to_missing?(n, a = false) = @b.respond_to?(n, a)
  def method_missing(n, *args, &blk) = @b.__send__(n, *args, &blk)
end
p Proxy.new([1, 2]).size, Proxy.new("ab").upcase, Proxy.new([3, 4]).map { |x| x + 1 }

[Base, Small, Tiny, Plain].each { |k| p [k.new.limit, k.new.label] }
p Base.instance_methods(false).sort, Plain.instance_methods(false)
p Plain.method_defined?(:limit), Base.new.method(:limit).call
