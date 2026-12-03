# A local that holds an ivar's Array and also takes another value -- a
# literal in a block, a conditional write, `||=`, a multiple assignment's
# target -- widens the ivar for good when it stores a value of another
# kind, as a local that only ever holds the ivar widens it when the store
# is still of another kind once the types settle.
class K1
  def initialize = (@a = [1]; @b = [2])
  def run
    into = @a
    [1, 2].each { |i| into = i == 1 ? [9] : @a }
    into.push("e")
    [@a, into]
  end
end
p K1.new.run
class K2
  def initialize = (@a = [1.5])
  def run
    into = @a
    [1].each { into << :s }
    @a
  end
end
p K2.new.run
class K3
  def initialize = (@a = [1])
  def run(f)
    x = @a
    x = [7] if f
    x << "z"
    [@a, x]
  end
end
k = K3.new; p k.run(false); p k.run(true)
class K4
  def initialize = (@a = [1])
  def run
    x = @a
    x ||= [3]
    x << 2.5
    @a
  end
end
p K4.new.run
class K5
  def initialize = (@a = [1])
  def run
    x = @a
    y, x = 0, [4]
    x << "q"
    [@a, x]
  end
end
p K5.new.run
class K6
  def initialize = (@a = [1.0, 2.0])
  def put(v) = (x = @a; x[0] = v; x = @a; x[1] = v; @a)
end
p K6.new.put(3.0)
p K6.new.put("s")
