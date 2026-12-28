# Object's method that yields, where the superclass is written out
# (`class Base < Object`) and a subclass has its own: the method that
# Base's instances run is Object's. With a block and without one, on self
# and on a receiver, for a name that every object answers too.
class Object
  def part
    return 5 unless block_given?
    yield 1
  end

  def tap
    return 5 unless block_given?
    yield 1
  end

  # (the compiler binds the block of a call of this name to its receiver)
  def instance_eval
    yield 1
    :object
  end
end

class Base < Object
  def bare = [part, tap]
  def on_self = [self.part { |x| x + 1 }, self.tap { |x| x + 1 }]
end

class Sub < Base
  def part = 7
  def tap = block_given? ? yield(9) : "none"
end

# a block passed on, whose return leaves the method that wrote it
class Base
  def mid(&b) = part(&b)
  def leave
    mid { |x| return x * 7 }
    :fell
  end
end

class Gives < Base
  def part = [:own, yield(3)]
end
p Base.new.leave, Gives.new.leave

def run(r)
  x = r.tap
  p x, r.part, r.tap { |v| v * 2 }, r.part { |v| v * 2 }
end
run(Base.new)
def other(r) = r
s = other(Sub.new)
p s.bare, s.on_self, Base.new.bare, Base.new.on_self
s = Base.new if ARGV.size > 0
run(s)

class Evals
  def run = instance_eval { |x| puts "b#{x}" }
end

class EvalsSub < Evals
  def instance_eval
    yield 2
    :sub
  end
end
e = [Evals.new]
e << EvalsSub.new if ARGV.size > 0
e.each { |o| p o.run }
