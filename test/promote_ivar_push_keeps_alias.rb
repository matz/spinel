# Under --int-overflow=promote, an instance variable that holds an Array
# another variable or constant names too, given a push of a value that may be
# past the word, is still that Array: it was copied into a general one as it
# was stored, and neither saw what the other was given after.
class Held
  def initialize(v) = @v = v
  def add(x) = @v << x
  def all = @v
end

v = [0, 0]
held = Held.new(v)
held.add(5)
v[0] = 9
p held.all, v, held.all.equal?(v)
held.add(1 << 70)
p held.all, v

class Assigned
  attr_accessor :v
  def add(x) = @v.push(x)
end

w = [1]
a = Assigned.new
a.v = w
a.add(2)
p w, a.v.equal?(w)

class Listed
  ALL = [1, 2]
  def initialize = @v = ALL
  def add(x) = @v.unshift(x)
end

Listed.new.add(3)
p Listed::ALL
