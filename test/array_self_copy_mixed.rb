class Mixed
  def initialize
    @items = []
  end

  def add(a)
    @items << a
  end

  def copy_first
    @items[1] = @items[0]
  end

  def at(i)
    @items[i]
  end
end

m = Mixed.new
m.add(1)
m.add("s")
m.copy_first
p m.at(1)
