# mm_kept_block_self beside more classes with a method_missing than a call is split over.
class Hook0
  def method_missing(name, *args) = [:hook0, name]
  def respond_to_missing?(*) = true
end
p Hook0.new.other
class Hook1
  def method_missing(name, *args) = [:hook1, name]
  def respond_to_missing?(*) = true
end
p Hook1.new.other
class Hook2
  def method_missing(name, *args) = [:hook2, name]
  def respond_to_missing?(*) = true
end
p Hook2.new.other
class Hook3
  def method_missing(name, *args) = [:hook3, name]
  def respond_to_missing?(*) = true
end
p Hook3.new.other
class Hook4
  def method_missing(name, *args) = [:hook4, name]
  def respond_to_missing?(*) = true
end
p Hook4.new.other
class Hook5
  def method_missing(name, *args) = [:hook5, name]
  def respond_to_missing?(*) = true
end
p Hook5.new.other
class Hook6
  def method_missing(name, *args) = [:hook6, name]
  def respond_to_missing?(*) = true
end
p Hook6.new.other
class Hook7
  def method_missing(name, *args) = [:hook7, name]
  def respond_to_missing?(*) = true
end
p Hook7.new.other
class Hook8
  def method_missing(name, *args) = [:hook8, name]
  def respond_to_missing?(*) = true
end
p Hook8.new.other
class Hook9
  def method_missing(name, *args) = [:hook9, name]
  def respond_to_missing?(*) = true
end
p Hook9.new.other
class Hook10
  def method_missing(name, *args) = [:hook10, name]
  def respond_to_missing?(*) = true
end
p Hook10.new.other
class Hook11
  def method_missing(name, *args) = [:hook11, name]
  def respond_to_missing?(*) = true
end
p Hook11.new.other
class Hook12
  def method_missing(name, *args) = [:hook12, name]
  def respond_to_missing?(*) = true
end
p Hook12.new.other
class Hook13
  def method_missing(name, *args) = [:hook13, name]
  def respond_to_missing?(*) = true
end
p Hook13.new.other
class Hook14
  def method_missing(name, *args) = [:hook14, name]
  def respond_to_missing?(*) = true
end
p Hook14.new.other
class Hook15
  def method_missing(name, *args) = [:hook15, name]
  def respond_to_missing?(*) = true
end
p Hook15.new.other
class Hook16
  def method_missing(name, *args) = [:hook16, name]
  def respond_to_missing?(*) = true
end
p Hook16.new.other
class Proxy
  attr_reader :kept
  def initialize = @kept = []
  def method_missing(name, *args, **opts, &block)
    block ? (@kept << block) : [:missing, name, args]
  end
  def respond_to_missing?(name, all = false) = true
end
class Row
  def initialize(v) = @v = v
  def ready = :ready
  def add(n) = @v + n
end

proxy = Proxy.new
proxy.instance_eval { guard { ready } }
proxy.instance_eval { guard(1, k: 2) { self.ready } }
proxy.instance_exec(1) { |_| after { add(2) } }
proxy.instance_eval { self.after { [1, 2].map { |i| add(i) } } }
proxy.kept.each { |b| p Row.new(5).instance_exec(&b) }

# the proxy itself, one whose singleton class has the method, one of a subclass that has it, and another hook's object
class Named < Proxy
  def ready = :named
end
single = Proxy.new
def single.ready = :single
maker = Proxy.new
maker.instance_eval { guard { ready } }
maker.instance_eval { guard { self.ready } }
maker.instance_eval { guard { ready() } }
maker.instance_eval { guard { [1].map { |i| ready }.first } }
maker.kept.each do |b|
  p maker.instance_exec(&b), single.instance_exec(&b), Named.new.instance_exec(&b), Hook3.new.instance_exec(&b)
end
