class Base
  def self.read(x, &block) = [self, block.call(x)]
end
class Sub < Base
  def self.read = :override
end

def mark(label, value)
  p label
  value
end

u = Base.method(:read).unbind
p u.bind_call(Sub, 2) { |x| x * 3 }
begin
  u.bind_call(mark(:receiver, Sub.new), mark(:argument, 2), &mark(:block, nil))
rescue TypeError => e
  p e.message
end

module Feature
  def self.read = :feature
end
class Consumer
  include Feature
end
p Feature.method(:read).unbind.bind_call(Feature)
begin
  Feature.method(:read).unbind.bind_call(Consumer)
rescue TypeError => e
  p e.message
end

# The saved block wrapper belongs to the old definition.
class Base
  def self.read(x) = yield(x + 1)
end
p u.bind_call(Sub, 2) { |x| x * 3 }
p Base.method(:read).unbind.bind_call(Sub, 2) { |x| x * 3 }

class Base
  def self.options(**kw) = kw
end
options = Base.method(:options).unbind
kw = {x: 1}
p options.bind_call(Base, **kw, y: (kw[:x] = 2))
p options.bind_call(Base, **kw, &(kw[:x] = 3; nil))
p kw

# A default is evaluated with the block from this call.
class Base
  def self.optional(x = block_given? ? yield(1) : :none) = x
end
opt = Base.method(:optional).unbind
p opt.bind_call(Sub) { |x| x + 1 }
p opt.bind_call(Sub)

# The same block receives an Integer from the default and an Array
# from the forwarding method. Both invocations share its captures.
def forward(&b)
  p Base.method(:optional).unbind.bind_call(Sub, &b)
  p yield([4, 5])
end
seen = []
forward { |v| seen << v; [v] }
p seen

def nested
  Base.method(:optional).unbind.bind_call(Sub) { |x| [x, block_given?] }
end
p nested {}
p nested
