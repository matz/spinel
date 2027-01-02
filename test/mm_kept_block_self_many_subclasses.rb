# A block a proxy's method_missing keeps, with more subclasses of the proxy than a receiver's split lists: its calls are
# the method_missing's on each of them, and the method of the one that has it.
class Proxy
  attr_reader :kept
  def initialize = @kept = []
  def method_missing(name, *args, &block)
    block ? (@kept << block) : [:missing, name, args]
  end
  def respond_to_missing?(*) = true
end
class Sub0 < Proxy; end
class Sub1 < Proxy; end
class Sub2 < Proxy; end
class Sub3 < Proxy; end
class Sub4 < Proxy; end
class Sub5 < Proxy; end
class Sub6 < Proxy; end
class Sub7 < Proxy; end
class Sub8 < Proxy; end
class Sub9 < Proxy; end
class Sub10 < Proxy; end
class Sub11 < Proxy; end
class Sub12 < Proxy; end
class Sub13 < Proxy; end
class Sub14 < Proxy; end
class Sub15 < Proxy; end
class Sub16 < Proxy; end
class Ready < Sub1
  def ready = :ready
end

[Sub0, Sub1, Sub2, Sub3, Sub4, Sub5, Sub6, Sub7, Sub8, Sub9, Sub10, Sub11, Sub12, Sub13, Sub14, Sub15, Sub16].each(&:new)
maker = Proxy.new
maker.instance_eval { self.guard { ready } }
maker.instance_eval { self.guard { self.ready } }
maker.instance_eval { self.guard { [1].map { |i| add(i) } } }
single = Sub2.new
def single.ready = :single
maker.kept.each do |b|
  p maker.instance_exec(&b), Sub0.new.instance_exec(&b), Sub16.new.instance_exec(&b)
  p Ready.new.instance_exec(&b), single.instance_exec(&b)
end
