# The block `inject(&b)` hands over is the one b holds when the call starts, though the receiver's each replaces b.
class Swaps
  include Enumerable
  def initialize(swap) = @swap = swap
  def each
    @swap.call
    yield 2
    yield 1
    yield 5
    self
  end
end

def folded(name, &b)
  t = Swaps.new(proc { b = proc { |x, y| x * 100 + y } })
  r = case name
      when :inject then t.inject(&b)
      when :reduce then t.reduce(&b)
      when :seeded then t.inject(10, &b)
      end
  [r, b.call(1, 2)]
end

p folded(:inject) { |x, y| x + y }
p folded(:reduce) { |x, y| x - y }
p folded(:seeded) { |x, y| x + y }

# a local that holds a proc
add = proc { |x, y| x + y }
t = Swaps.new(proc { add = proc { |x, y| 0 } })
p t.inject(&add)
p add.call(3, 4)

# the receiver is evaluated once, ahead of the block's read
def made(log, &b)
  mk = proc { log << :made; Swaps.new(proc { b = proc { |x, y| 0 } }) }
  mk.call.inject(&b)
end
log = []
p made(log) { |x, y| x * y }
p log

# a block that writes the local after the call started, on an Array
def on_array(&b)
  w = proc { b = nil }
  r = [1, 2, 3].inject(&b)
  w.call
  [r, b]
end
p on_array { |x, y| x + y }

# a receiver that is a method of the program's runs before the block is read
class Obj
  def initialize(sw) = @sw = sw
  def __enum_values = (@sw.call; [2, 3, 4])
end
def after(&b)
  Obj.new(proc { b = proc { |x, y| x * y } }).__enum_values.inject(&b)
end
p after { |x, y| x + y }
