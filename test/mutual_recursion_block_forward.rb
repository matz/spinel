# Two methods that call each other and hand their block on with `&b`:
# each is a real function taking the block, as a self-call is.
def walk(n, m, &b)
  walk2(n - 1, m, &b) if n > 0
end
def walk2(n, m, &b)
  walk(n - 1, m, &b) if n > 0
end
p walk(2, []) { |a| a << 1 }

def hop(n, m, &b)
  if n > 0
    hop2(n - 1, m, &b)
  else
    b.call(m)
  end
end
def hop2(n, m, &b)
  hop(n - 1, m, &b)
end
p hop(3, []) { |a| a << 1 }
p hop(4, [0]) { |a| a << 2 }

def ping(n, &b)
  pong(n - 1, &b) if n > 0
end
def pong(n, &b)
  ping(n - 1, &b) if n > 0
end
p ping(2) { 1 }

def down(n, acc, &b)
  return yield(acc) if n == 0
  down2(n - 1, acc + [n], &b)
end
def down2(n, acc, &b) = down(n, acc, &b)
p down(3, []) { |a| a.sum }
