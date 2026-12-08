# A push inside a parenthesized conditional is emitted as an expression of
# that conditional, not as a statement of its own, so no refresh follows it:
# the loop keeps no cached header of the array it grows, and the store into
# a[0] after the push reaches the array's new storage.
def pc_if(n)
  a = [0]
  n.times { |i| (a << i if i >= 0); a[0] = a[0] + 1 }
  [a[0], a.size]
end

def pc_unless(n)
  b = [0]
  n.times { |i| (b << i unless i < 0); b[0] = b[0] + 1 }
  [b[0], b.size]
end

def pc_ternary(n)
  c = [0]
  n.times { |i| (i < 0 ? 0 : c << i); c[0] = c[0] + 1 }
  [c[0], c.size]
end

def pc_paren_if(n)
  d = [0]
  n.times { |i| ((d << i) if i >= 0); d[0] = d[0] + 1 }
  [d[0], d.size]
end

# parentheses right around the push leave it a statement of its own
def pc_double(n)
  e = [0]
  n.times { |i| ((e << i)); e[0] = e[0] + 1 }
  [e[0], e.size]
end

p pc_if(1000)
p pc_unless(1000)
p pc_ternary(1000)
p pc_paren_if(1000)
p pc_double(1000)
