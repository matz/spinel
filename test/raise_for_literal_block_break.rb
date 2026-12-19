# A method that raises unless its argument holds is taken to raise when a
# call passes it false or nil -- but not when the call passes a block: the
# method may yield to it first, and a `break` there leaves the call with
# the break's value, nil included.
def check(p)
  yield
  raise "no" unless p
end

def pick(n)
  return n * 2 if n > 0
  check(false) { break nil }
end
x = pick(-1)
p pick(3), x, x.nil?

def check_each(p)
  [1].each { |v| yield v }
  raise "no" unless p
end

def pick_each(n) = n > 0 ? n * 2 : check_each(nil) { |v| break nil }
p pick_each(3), pick_each(-1)

def check_val(p)
  yield
  raise "no" unless p
  7
end

def pick_val(n)
  return n * 2 if n > 0
  check_val(false) { break 5 }
end
p pick_val(-1)
begin
  check_val(false) { 1 }
rescue RuntimeError => e
  p e.message
end
