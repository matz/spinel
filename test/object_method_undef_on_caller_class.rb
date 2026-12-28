# A call that reaches Object's method, in a class that undefines the name:
# the call raises there, and a subclass with its own method runs that one.
class Object
  def tick
    yield 1 if block_given?
    :root
  end

  def tock(&b) = :root
end

class Base
  undef tick
  undef_method :tock

  def block = tick { |x| p x }
  def on_self = self.tick { |x| p x }
  def plain = tick()
  def self_plain = self.tick
  def tock_block = tock { |x| p x }
  def tock_plain = self.tock
end

class Mid < Base; end

class Sub < Mid
  def tick
    yield 2 if block_given?
    :sub
  end

  def tock(&b)
    b&.call(3)
    :sub
  end
end

class Later
  def block = tick { |x| p x }
  def plain = self.tick
end

class LaterSub < Later
  def tick
    yield 4 if block_given?
    :later
  end
end

def show
  p yield
rescue NoMethodError => e
  p e.name
end

[Base, Mid, Sub].each do |k|
  o = k.new
  show { o.block }
  show { o.on_self }
  show { o.plain }
  show { o.self_plain }
  show { o.tock_block }
  show { o.tock_plain }
end

show { LaterSub.new.block }
show { LaterSub.new.plain }

class Later
  undef tick
end

[Later, LaterSub].each do |k|
  o = k.new
  show { o.block }
  show { o.plain }
end
