# `next []` beside a last statement that answers a table of rows or of objects: the empty Array is built as that table
# (each has a builder of its own, as one boxed use boxes the builder for all, and a `run` keeps its value, a name Ruby
# may call)
class Ob
  def initialize(v) = @v = v
end
M = Mutex.new

def floats(n) = Array.new(n) { Array.new(2, 0.5) }
class Floats
  def either(x)
    x ? yield : 5
  end
  def run(x)
    either(x) { next [] if x; floats(2) }
  end
end
Floats.new.run(true)
Floats.new.run(false)
puts "floats"

def ints(n) = Array.new(n) { |i| [i, 2] }
class Ints
  def either(x)
    x ? yield : 5
  end
  def run(x)
    either(x) { next ([]) if x; ints(2) }
  end
end
Ints.new.run(true)
Ints.new.run(false)
puts "ints"

def strs(n) = Array.new(n) { |i| ["a", i.to_s] }
class Strs
  def either(x)
    x ? yield : 5
  end
  def run(x)
    either(x) { next [] if x; M.synchronize { strs(2) } }
  end
end
Strs.new.run(true)
Strs.new.run(false)
puts "strs"

def obs(n) = Array.new(n) { |i| Ob.new(i) }
class Obs
  def either(x)
    x ? yield : 5
  end
  def run(x)
    either(x) { next [] if x; obs(2) }
  end
end
Obs.new.run(true)
Obs.new.run(false)
puts "obs"

def saved(n) = Array.new(n) { |i| Ob.new(i) }
class Saved
  def either(x)
    begin
      yield
    rescue ArgumentError
      []
    end
  end
  def run(x)
    either(x) { next [] if x; raise ArgumentError if x.nil?; saved(2) }
  end
end
Saved.new.run(true)
Saved.new.run(false)
Saved.new.run(nil)
puts "saved"

# and read: the value is the empty Array, or the table
def grid(n) = Array.new(n) { |i| [i, 0.5] }
def sized
  r = yield
  r.size
end
def run_g(x)
  sized { next [] if x; grid(2) }
end
p run_g(true), run_g(false)
