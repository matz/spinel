# An empty [] a helper only pushes into holds the helper's element kind
# however the helper spells its pushes: at its tail, in a conditional arm,
# beside a rescue, answering the Array, recursively, from initialize, or
# answering a value a blockless call computes from it (sum, count, sort).
def tail(list, v) = list << v

def guarded(list, v)
  list << v if v > 0
end

def rescued(list, v)
  list << v
rescue ArgumentError
  nil
end

def answered(list, v)
  list.push(v)
  list
end

def walk(list, n)
  list << n
  walk(list, n - 1) if n > 0
end

def totalled(list, v)
  list << v
  list.sum + list.count + list.sort.size
end

class Sink
  def initialize(list)
    list.push(7)
  end
end

class Bag
  def initialize
    @a = []
    @b = []
    @c = []
    @d = []
    @e = []
    @f = []
    @g = []
  end

  def run
    tail(@a, 1)
    guarded(@b, 2)
    rescued(@c, 3)
    answered(@d, 4)
    walk(@e, 2)
    Sink.new(@f)
    totalled(@g, 5)
    [@a, @b, @c, @d, @e, @f, @g].map(&:sum)
  end
end

p Bag.new.run
