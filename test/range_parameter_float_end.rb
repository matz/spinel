# All these values walk by Integers. Their endpoints can still differ.
def read_end(r) = r.end
def read_last(r) = r.last
def read_max(r) = r.max
def through(r)
  copy = r
  p read_end(copy), read_last(copy), read_max(copy), copy.minmax, copy.last(1)
end

through(1..3)
through(Range.new(1, 2.5))
through(1..3.0)
through(4..2.5)
p read_end(1..)
begin
  read_last(1..)
rescue RangeError => e
  puts e.message
end
begin
  p read_max(1...2.5)
rescue TypeError => e
  puts e.message
end

# Reverse-ordered local copy chains must keep the fixpoint running on flag-only
# Float-end updates until the flag reaches the last local.
def copy_chain(r)
  a = 1..2
  b = 1..2
  c = 1..2
  d = 1..2
  e = 1..2
  f = 1..2
  i = 0
  while i < 6
    f = e
    e = d
    d = c
    c = b
    b = a
    a = r
    i += 1
  end
  p f.end, f.last
  0
end

copy_chain(1..2)
copy_chain(1..2.5)

def multi_chain(r)
  a = 1..2
  b = 1..2
  c = 1..2
  d = 1..2
  i = 0
  while i < 4
    d, c, b, a = c, b, a, r
    i += 1
  end
  p d.end, d.last
  0
end

multi_chain(1..2)
multi_chain(1..2.5)

def pattern_and_lambda(r)
  r => x
  p x.end, x.last
  case r
  when ->(y) { p y.end, y.last; true }
    0
  end
end

pattern_and_lambda(1..2)
pattern_and_lambda(1..2.5)
