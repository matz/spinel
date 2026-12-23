# An ensure in the inner method can see returns from three methods.
# Each value must reach its own caller, with its original Ruby type.
def inner(x)
  return :inner if x == 3
  yield x
  :done
ensure
  GC.start
  p :cleanup
end

def middle(x)
  p inner(x) { |v| return "middle" if v == 2; yield v }
  "done"
end

def outer(x)
  p middle(x) { |v| return 99 if v == 1 }
  :done
end

p outer(1)
p outer(2)
p outer(3)

# A yield-only inline leaves the caller's nullable result slot in force.
def yielding(flag)
  yield flag
  1
ensure
  GC.start
end

def nullable(flag)
  p yielding(flag) { |v| return 99 if v == 1 }
  nil
ensure
  p :after_yield
end

p nullable(1), nullable(2)
