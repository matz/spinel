# Bare `new(...)` inside a forwarding class method `def self.make(...)`
# checks the selected subclass's `initialize` arity against the forwarded
# argument count rather than silently padding missing parameters.
class Base
  def self.make(...) = new(...)
  def initialize(x) = (@x = x)
end
class Child < Base
  def initialize(x, y) = (@x = x + y)
end

puts Base.make(1).class
puts Child.make(1, 2).class
begin
  puts Child.make(1).class
rescue ArgumentError => error
  puts "#{error.class}: #{error.message}"
end

# Keeping `...` in the __fwd_N model (a yielding initialize elsewhere beside
# a block-taking FwdBase#initialize) must still raise ArgumentError on shortfall.
class YieldInit
  def initialize
    yield 1 if block_given?
  end
end

class FwdBase
  def self.make_one(...) = new(...)
  def initialize(x, &blk) = (@x = x)
end
class FwdChild < FwdBase
  def initialize(x, y) = (@x = x + y)
end
class FwdOverride < FwdBase
  def self.make_one(...) = :override
  def initialize(x, y) = (@x = x + y)
end

puts FwdBase.make_one(1).class
begin
  puts FwdChild.make_one(1).class
rescue ArgumentError => error
  puts "#{error.class}: #{error.message}"
end
begin
  puts FwdOverride.method(:make_one).super_method.call(1).class
rescue ArgumentError => error
  puts "#{error.class}: #{error.message}"
end

class FwdPairBase
  def self.make_pair(...) = new(...)
  def initialize(x, y = 0, &blk) = (@x = x + y)
  class << self
    alias build_pair make_pair
  end
end
class FwdPairChild < FwdPairBase
  def self.make_pair(...) = :override
  def initialize(x, y) = (@x = x + y)
end

puts FwdPairBase.make_pair(1, 2).class
puts FwdPairChild.build_pair(1, 2).class
