# Regression coverage for dynamic-send unsettled receiver tracing and
# method_missing nil-receiver propagation through diamond local/method chains.

class LabelBox
  def initialize(tag)
    @tag = tag
  end

  def self.make(tag)
    new(tag)
  end

  def label
    "box:#{@tag}"
  end
end

def dsend_diamond(flag)
  w1 = flag ? LabelBox.make("ok") : 1
  w2 = flag ? w1 : w1
  arr = [w2, 1]
  recv = arr[0]
  if flag
    recv.send(:label)
  else
    recv.send(:to_s)
  end
end

p dsend_diamond(true)
p dsend_diamond(false)

class NilClass
  def method_missing(name, *args)
    "nil_mm:#{name}:#{args.size}"
  end
end

class Item
  def ping(x)
    "item:#{x}"
  end
end

def empty_helper
end

# Put the recursive arm before the nil arm to exercise cycle handling.
def recursive_pick(n, item)
  if n > 1
    recursive_pick(n - 1, item)
  elsif n == 1
    item
  else
    nil
  end
end

def mm_from_empty(flag)
  v1 = flag ? Item.new : empty_helper
  v2 = flag ? v1 : v1
  v2.ping(0)
end

def mm_from_one_armed_if(flag)
  it = Item.new
  v1 = (it if flag)
  v2 = flag ? v1 : v1
  v2.ping(1)
end

def mm_from_recursive(n)
  v1 = recursive_pick(n, Item.new)
  v2 = n == 99 ? v1 : v1
  v2.ping(n)
end

p mm_from_empty(false)
p mm_from_empty(true)
p mm_from_one_armed_if(false)
p mm_from_one_armed_if(true)
p mm_from_recursive(0)
p mm_from_recursive(2)

# Nested write chains and &&= on a nilable target must preserve NilClass#method_missing.
def mm_from_nested_writes(flag)
  it = Item.new
  v = (a = b = c = d = e = f = g = h = i = (flag ? it : nil))
  v.ping(3)
end

def mm_from_and_write(flag)
  x = flag ? Item.new : nil
  v = (x &&= Item.new)
  v.ping(4)
end

p mm_from_nested_writes(false)
p mm_from_nested_writes(true)
p mm_from_and_write(false)
p mm_from_and_write(true)
