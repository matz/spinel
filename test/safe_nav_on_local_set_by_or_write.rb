# `s&.m` on a local that starts as nil and gets a value only through
# `||=` (or another write whose value the slot's type does not show)
# calls m once the local holds one.

def drain(items)
  skipped = nil
  items.each { |x| (skipped ||= []) << x if x.odd? }
  out = []
  out << skipped.pop while skipped&.first
  out
end
p drain([1, 2, 3])
p drain([2])

sequence = Proc.new do |items|
  sk = nil
  items.each { |x| (sk ||= []) << x if x > 1 }
  r = []
  r << sk.pop while sk&.first
  r
end
p sequence.call([1, 2, 3])

def first_of(n)
  s = nil
  s ||= [] if n > 0
  s << n if s
  s&.first
end
p first_of(5)
p first_of(0)

def counted(n)
  c = nil
  c &&= 1
  c ||= 0 if n > 1
  c += n if c
  c&.succ
end
p counted(3)
p counted(1)

def pair(a)
  x, y = nil
  x, y = a if a
  [x&.size, y&.size]
end
p pair(["ab", "c"])
p pair(nil)

# a local that only ever holds nil still answers nil
def only_nil(z = nil)
  r = nil
  [r&.size, z&.size]
end
p only_nil

# the same at the top level
s = nil
s ||= []
s << 1
p s&.first
p s&.size

t = nil
p t&.first

# a method whose tail is the safe-navigated call
def tail_size
  h = nil
  h ||= []
  h&.size
end
p tail_size

def tail_hash_size
  h = nil
  h ||= {}
  h&.size
end
p tail_hash_size

def tail_size_after_block
  h = nil
  [1, 2].each { |i| (h ||= []) << i }
  h&.size
end
p tail_size_after_block

def tail_size_still_nil
  h = nil
  [].each { |i| (h ||= []) << i }
  h&.size
end
p tail_size_still_nil
