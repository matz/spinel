# `a.length.times { |e| k = a[e] }` reads an element as `while e < a.length`
# does: an Integer or Float, never nil, so a local bound to it is plain.
# Where the block's body may shrink the array or move the index, the read
# can still meet the nil past the end, and prints it.

def sum_len(a, b)
  s = 0
  a.length.times do |e|
    k = a[e]
    s += b[k]
  end
  s
end

def sum_size_local(a)
  n = a.size
  s = 0
  n.times do |e|
    v = a[e]
    s += v * 2
  end
  s
end

def scale_floats(f)
  t = 0.0
  f.length.times do |e|
    x = f[e]
    t += x * 1.5
  end
  t
end

def skip_one(a)
  s = 0
  a.size.times do |e|
    next if e == 1
    w = a[e]
    s += w
  end
  s
end

def grow_each(a)
  out = []
  a.size.times do |e|
    a << e
    g = a[e]
    out << g
  end
  out
end

# the array shrinks under the loop: later reads are past the end
def shrinking(a)
  out = []
  a.length.times do |e|
    x = a[e]
    a.pop
    out << x.inspect
  end
  out.join(",")
end

# a call may shrink it
def drop_first(a)
  a.shift
end

def shrinking_call(a)
  out = []
  a.length.times do |e|
    drop_first(a)
    y = a[e]
    out << y.inspect
  end
  out.join(",")
end

# the body moves the index
def moved(a)
  out = []
  a.length.times do |e|
    e += 2
    z = a[e]
    out << z.inspect
  end
  out.join(",")
end

# the length was taken before the array shrank
def stale_length(a)
  n = a.size
  a.pop
  out = []
  n.times do |e|
    q = a[e]
    out << q.inspect
  end
  out.join(",")
end

# a gap a write past the end left holds nil
def with_gap
  a = [1, 2, 3]
  a[5] = 4
  out = []
  a.length.times do |e|
    h = a[e]
    out << h.inspect
  end
  out.join(",")
end

puts sum_len([0, 2, 1, 2], [10, 20, 30])
puts sum_size_local([3, 4, 5])
puts scale_floats([1.0, 2.5])
puts skip_one([1, 2, 3, 4, 5])
p grow_each([9, 8])
puts shrinking([1, 2, 3, 4])
puts shrinking_call([1, 2, 3, 4])
puts moved([1, 2, 3, 4])
puts stale_length([1, 2, 3])
puts with_gap
