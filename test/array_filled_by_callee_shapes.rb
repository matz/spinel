# An empty [] a helper only pushes into holds the helper's element kind
# however the helper spells its pushes: at its tail, in a conditional arm,
# beside a rescue, answering the Array, recursively, or from initialize.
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
  end

  def run
    tail(@a, 1)
    guarded(@b, 2)
    rescued(@c, 3)
    answered(@d, 4)
    walk(@e, 2)
    Sink.new(@f)
    [@a, @b, @c, @d, @e, @f].map(&:sum)
  end
end

p Bag.new.run
