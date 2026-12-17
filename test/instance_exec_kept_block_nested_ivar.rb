# A block kept by a method and later run by instance_exec on another object
# reads and writes that object's ivars in the blocks nested in it too, as it
# does in its own body; called as written, they are its maker's.
class Record
  def initialize(items) = (@items = items; @total = 0)
  def total = @total
end

class Hooks
  def initialize = (@hooks = {})
  def on(name, &block) = (@hooks[name] = block)
  def [](name) = @hooks[name]
end

class Runner
  def initialize(hook) = (@hook = hook)
  def run(record) = record.instance_exec(&@hook)
end

hooks = Hooks.new
hooks.on(:sum) { @items.each { |i| @total += i } }
hooks.on(:mark) { [1].each { @seen = :yes } }
hooks.on(:deep) { [1, 2].each { |a| [10].each { |b| @deep = (@deep || 0) + a * b } } }

r = Record.new([1, 2, 3])
Runner.new(hooks[:sum]).run(r)
p r.total
Runner.new(hooks[:mark]).run(r)
Runner.new(hooks[:deep]).run(r)
p r.instance_variables
p r.instance_variable_get(:@deep)

class Maker
  def initialize = (@count = 0)
  def build(hooks) = hooks.on(:tick) { [1, 1].each { @count += 1 } }
  def count = @count
end

m = Maker.new
m.build(hooks)
hooks[:tick].call
p m.count
other = Record.new([])
Runner.new(hooks[:tick]).run(other) rescue p $!.class

# a `defined?` of an ivar in a nested block still asks after the ivar
class Asker
  def initialize = (@x = 1)
  def build(hooks) = hooks.on(:ask) { [1].map { defined?(@x) } }
end
Asker.new.build(hooks)
p hooks[:ask].call

# the ivar itself, not a class's own instance_variable_get
class Guarded
  def initialize = (@x = 5)
  def instance_variable_get(name) = :overridden
end
hooks.on(:peek) { [@x, [1].map { @x }] }
p Runner.new(hooks[:peek]).run(Guarded.new)
