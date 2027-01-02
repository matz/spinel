# A block handed to a name that method_missing takes, in a block an instance_eval runs on the proxy, and kept: it is run
# later on another object, whose methods its calls are, not the proxy's (`guard { ready }` in AASM's event block).
class Proxy
  attr_reader :kept
  def initialize = @kept = []
  def method_missing(name, *args, **opts, &block)
    block ? (@kept << block) : [:missing, name, args]
  end
  def respond_to_missing?(name, all = false) = true
end
class Event
  attr_reader :kept
  def initialize(&block)
    proxy = Proxy.new
    proxy.instance_eval(&block)
    @kept = proxy.kept
  end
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

from_event = Event.new do
  guard { ready }
  after { add(1) }
  after { @v }
  after { self.class.name }
  after { -> { add(3) }.call }
end
from_event.kept.each { |b| p Row.new(7).instance_exec(&b) }

# a name the object run on lacks too is its NoMethodError, and the proxy itself still takes it
lacking = Event.new { guard { nowhere(1) } }.kept[0]
begin
  Row.new(1).instance_exec(&lacking)
rescue NoMethodError => e
  puts e.message
end
p Proxy.new.instance_exec(&lacking)

# a method of another class's has the name and takes no block
class Unrelated
  def guard = :unrelated
end
p Unrelated.new.guard
named = Event.new do
  guard { @v }
  guard { ready }
  guard { add(4) }
end
named.kept.each { |b| p Row.new(9).instance_exec(&b) }
