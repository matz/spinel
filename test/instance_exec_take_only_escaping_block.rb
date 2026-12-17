# A block literal handed to a method of a name some method takes `&block` by
# is rebindable only when such a method may keep the block: one that only
# runs it, or hands it to an iterator that runs it, leaves it on its maker.
class Wrap
  def initialize(items) = (@items = items)
  def each(&block)
    @items.each(&block)
    self
  end
end

class Keeper
  def initialize = (@hooks = [])
  def on(&block) = (@hooks << block)
  def relay(&block) = on(&block)
  def run(o) = @hooks.each { |h| o.instance_exec(&h) }
end

class Tally
  def initialize = (@sum = 0)
  def add(xs)
    Wrap.new(xs).each { |x| @sum += x }
    [1, 2].each { |x| @sum += x * 10 }
    @sum
  end
end

class Rec
  def initialize = (@n = 1)
end

p Tally.new.add([1, 2, 3])
k = Keeper.new
k.on { @seen = :yes }
k.relay { @relayed = true }
r = Rec.new
k.run(r)
p r.instance_variables
