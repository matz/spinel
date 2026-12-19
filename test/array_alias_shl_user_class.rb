class Other
  def initialize
    @log = []
  end

  def <<(v)
    @log << v
    self
  end

  def log
    @log
  end
end

class Box
  attr_reader :items

  def initialize
    @ids = []
    @items = []
  end

  def getter
    @items
  end

  def fill(n)
    ids = @ids
    ids.clear
    ids << n
    p_ids = (@ids)
    p_ids << n + 1
    ids[0] + ids[1]
  end

  def fill_via_reader(n)
    x = items
    x << n
    y = getter
    y << n + 1
    x[0] + y[1]
  end
end

class OtherHolder
  attr_reader :items

  def initialize
    @items = Other.new
  end

  def push_other(v)
    x = @items
    x << v
    y = items
    y << v + 1
    @items.log
  end
end

def local_chain(n)
  a = []
  b = a
  c = b
  c << n
  b << n + 2
  a[0] + a[1]
end

box = Box.new
puts box.fill(10)
puts box.fill_via_reader(20)
puts local_chain(30)
p OtherHolder.new.push_other(5)
