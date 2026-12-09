# A block given to a boxed receiver that one class's method of the name runs
# by instance_eval, and another's (or a builtin's) runs as written: the block
# has the self of whichever runs it.
class Own
  def initialize = @en = 4
  def label = "Own"
  def each(&block) = instance_eval(&block)
  def go(&block) = instance_eval(&block)
end

class Plain
  def go(&block) = block.call(1)
end

# in a class method, the class's own ivars
class Inflections
  @en = 9
  def self.first(o)
    o.each { |k| return @en if k }
    nil
  end
end
p Inflections.first([1])
p Inflections.first([])
p Inflections.first(Own.new)

# an ivar the instance_eval's class has not
class Reader
  def initialize
    @pad = "pad"
    @mine = [1, 2, 3]
  end
  def first(o)
    o.each { |k| return @mine if k }
    nil
  end
end
p Reader.new.first([1])
p Reader.new.first(Own.new)

# one of the same name and another type, calls on self, and a write
class User
  def initialize
    @pad = 1.5
    @en = "user"
  end
  def label = "User"
  def run(o) = o.go { |k| "#{@en} #{label} #{self.class}" }
  def set(o)
    o.go { |k| @en = "set" }
    @en
  end
end
u = User.new
[Plain.new, Own.new].each { |o| puts u.run(o) }
p u.set(Own.new)
p u.set(Plain.new)

# self used in a nested block alone: run as written
class Nested
  def initialize = @out = []
  def run(o)
    o.each { |k| [k].each { |j| @out << j } }
    @out
  end
end
p Nested.new.run([1, 2])
Own.new.each { |k| k }

# a builtin that answers the name without reading the block (Array#size)
# leaves the block to the one class that runs it
class Sized
  def initialize = @x = "sized"
  def size(&b) = instance_eval(&b)
end
class Asker
  def initialize = @x = "asker"
  def ask(o) = o.size { [1].map { @x } }
end
p Asker.new.ask(Sized.new)
p Asker.new.ask([1, 2])
