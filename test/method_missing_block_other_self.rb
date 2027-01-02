# A block that an instance_eval runs on another object, given to a call that
# may reach a method_missing: its bare calls are that object's.
class Wrap
  def initialize(held) = @held = held
  def method_missing(name, *args, &blk) = @held.__send__(name, *args, &blk)
  def respond_to_missing?(name, priv = false) = @held.respond_to?(name, priv)
end

class Builder
  def initialize(&blk)
    @used = []
    instance_eval(&blk)
  end

  def use(x) = @used << x
  def only(x) = @used << [:only, x]
  def used = @used
end

def use(x) = p([:main, x])

# the receiver is a class, or a Wrap that forwards `new`
def make(kinds, i) = kinds[i].new { only 1; only 2 }
p make([Builder, 3], 0).used
p make([Wrap.new(Builder), 3], 0).used

# a name main answers too is the object's in the block
p Wrap.new(Builder).new { use 5 }.used
p Wrap.new(Builder).new { use 6; [7, 8].each { |x| use x }; use self.class }.used

# and main's in a block that runs where it is written
Wrap.new([9]).each { |x| use x }

module Kit
  def self.build = Wrap.new(Builder).new { use 10; only self.class }.used
end
p Kit.build

# an object that has a method and an instance variable of those names itself
class Own
  def initialize = @n = 3
  def use(x) = p([:own, x])
  def build = Wrap.new(Builder).new { use 11; use @n; only self.class }.used
end
p Own.new.build
