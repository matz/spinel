# A send by a computed name of a method a program adds to a builtin class
# (Random) or to a subclass of one (an Exception's), whose default reads an
# ivar of the receiver: such a method stays the send's own case, beside a
# plain class's method of the same name the run-time method table holds.
class Random
  def set(v) = (@x = v)
  def pick(a = @x) = a
end

class MyErr < StandardError
  def initialize(m)
    super(m)
    @y = m.size
  end
  def info(a = @y) = a
end

class Plain
  def initialize = @z = 3
  def info(a = @z) = a
  def pick(a = @z) = a * 2
end

r = Random.new(1)
r.set(7)
p r.send("pi" + "ck")
p Plain.new.send("pi" + "ck")
[MyErr.new("four"), Plain.new].each { |o| p o.send("in" + "fo") }
p r.send("pi" + "ck", 9)
p Plain.new.send("in" + "fo", 5)
