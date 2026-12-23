# A send by a run-time name on a receiver that may be one of several classes: the classes that do not answer the name
# take it to their method_missing, with the name, the arguments and the block, and the others keep their own method.
class Plain
  def initialize(v) = @v = v
  def size = @v
  def each_twice = [yield(@v), yield(@v + 1)]
  def label = "plain"
end
class Proxy
  def method_missing(name, *args, &blk)
    return super if name == :nope
    [:proxy, name, args, blk ? blk.call(10) : nil]
  end
  def respond_to_missing?(name, priv = false) = name != :nope
  def label = "proxy"
end
class SubProxy < Proxy
  def size = :sub_size
end
class Child < Plain
  def method_missing(name, *args) = [:child, name, args.sum]
  def respond_to_missing?(name, priv = false) = name == :extra
end
module Hook
  def method_missing(name, *args) = [:hook, name, args]
  def respond_to_missing?(*) = true
end
class Mixed
  include Hook
  def label = "mixed"
end
class Closed
  def method_missing(name, *args) = [:closed, name, args]
  def respond_to_missing?(*) = true
  def label = "closed"
  private def size = :private_size
end
class Bare
  def label = "bare"
  private def size = 7
end
def attempt
  yield
rescue NoMethodError => e
  [e.class, e.name, e.message]
end
def call_send(o, m, *args, &blk) = attempt { o.__send__(m, *args, &blk) }
def call_public(o, m, *args, &blk) = attempt { o.public_send(m, *args, &blk) }

all = [Plain.new(3), Proxy.new, SubProxy.new, Child.new(5), Mixed.new, Closed.new, Bare.new]
%w[size label].each do |n|
  all.each do |o|
    p [n, call_send(o, n.to_sym), call_public(o, n.to_sym)]
  end
end
[all[0], all[1], all[2], all[3]].each { |o| p call_send(o, :each_twice) { |x| x * 2 } }
%i[extra nope].each { |n| all.each { |o| p call_public(o, n, 1, 2) } }
p all.map { |o| [o.respond_to?(:size), o.respond_to?(:extra), o.respond_to?(:nope)] }

# the answer's type differs between an arm and the default
r = all.map { |o| call_send(o, :size) }
p r.map(&:class)
p r[0] + 1, r[1].length
