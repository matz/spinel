# A closure's cell for a local with a non-ASCII name is made before the
# closure takes it, as for an ASCII name: the proc keeps counting after the
# method that made it returns.
def counter
  café = 0
  -> { café += 1 }
end
def counter2
  n = 0
  -> { n += 1 }
end
c = counter; d = counter2
c.call; c.call; d.call
p c.call, d.call
