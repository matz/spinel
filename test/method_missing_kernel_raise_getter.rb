# A delegator whose abstract getter only raises, beside a method_missing
# that hands a block on: the raise is Kernel's, never the hook's, so the
# getter answers what the subclass's override holds.
class Dg
  def initialize(obj) = @o = obj
  def method_missing(m, *args, &block) = get.__send__(m, *args, &block)
  def respond_to_missing?(m, priv) = get.respond_to?(m, priv)
  def get = raise(NotImplementedError)
end

class SD < Dg
  def get = @o
end

class User
  def greet(x) = "hi #{x}"
end

puts SD.new(User.new).greet("al")
p SD.new([1, 2, 3]).first(2)
p SD.new([1, 2, 3]).first
p SD.new([4, 5, 6]).take(1)
p SD.new({a: 1, b: 2}).first(1)

# the same with keywords handed on too
class Dk
  def initialize(obj) = @o = obj
  def method_missing(m, *args, **kw, &block) = get.__send__(m, *args, **kw, &block)
  def get
    raise NotImplementedError, "need get"
  end
end

class SK < Dk
  def get = @o
end

p SK.new([1, 2, 3]).first(2)
p SK.new("abc").upcase

begin
  Dk.new([1]).first(1)
rescue NotImplementedError => e
  puts e.message
end

# a bare name no method answers still reaches the hook
class Hook
  def method_missing(m, *args) = "hook #{m} #{args.size}"
  def run = zork(1, 2)
end
p Hook.new.run
