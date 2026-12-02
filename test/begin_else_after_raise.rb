# A begin whose body ends in a raise never runs its else: its value is
# the rescue clauses' alone, whatever the else would have given.

w = begin
  raise "x"
rescue
  4
else
  "else"
end
p w

# an else of another type, with an ensure
v = begin
  raise ArgumentError, "a"
rescue ArgumentError
  [1, 2]
else
  :sym
ensure
  puts "ensure"
end
p v

# an empty else
e = begin
  fail "y"
rescue
  7
else
end
p e

# in a method, as its value
def m
  begin
    raise "z"
  rescue => ex
    ex.message
  else
    42
  end
end
p m

def n = (begin; raise "q"; rescue; 1.5; else; "e"; end)
p n

# a method's own body with rescue and else
def d(x)
  raise "d" if x
  raise "always"
rescue
  :rescued
else
  "never"
end
p d(true), d(false)

# the else still runs when the body does not end in a raise
def ok(x)
  begin
    raise "r" if x
    1
  rescue
    2
  else
    3
  end
end
p ok(true), ok(false)
