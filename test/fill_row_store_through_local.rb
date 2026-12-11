# A row a fill builds (`[Array.new(3, 0)]`) read into a local and stored
# into with a value of another kind is the table's own row: the store lands
# in it, not in a converted copy.
class Box
  def initialize
    @banks = [Array.new(3, 0)]
  end

  def bank0
    @banks[0]
  end

  def fill(src)
    dm = @banks[0]
    dm[0] = src[0]
    dm[2] = src[1]
    nil
  end
end

b = Box.new
b.fill([7, "x"])
p b.bank0

def local_table(src)
  t = [Array.new(2, 0.5), Array.new(2, 1.5)]
  row = t[1]
  row[0] = src[0]
  t
end

p local_table([:s, 1])
