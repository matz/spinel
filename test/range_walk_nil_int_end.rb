# A Range whose Integer end may hold nil (`n = [7][i]`, out of range here)
# is open at run time. Its counted walks step down from 5 until the block
# breaks, as master's guarded walk did (a count of the passes down to the
# open end's sentinel, the word's top, made none), whether the Range is
# written as the receiver or held by a local, and step and each up the same.
# With the end present the same walks stop at it.

def walks(n)
  out = []
  c = 0
  (5..n).step(-1) { |i| c += 1; break if c > 3 }
  out << c
  c = 0
  (5...n).step(-2) { |i| c += 1; break if c > 3 }
  out << c
  r = (5..n)
  c = 0
  r.step(-1) { |i| c += 1; break if c > 3 }
  out << c
  q = (5...n)
  c = 0
  q.step(-3) { |i| c += 1; break if c > 3 }
  out << c
  c = 0
  q.each { |i| c += 1; break if c > 3 }
  out << c
  c = 0
  (5..n).each { |i| c += 1; break if c > 3 }
  out << c
  c = 0
  r.step(2) { |i| c += 1; break if c > 3 }
  out << c
  out
end

p walks([7][1])
p walks([7][0])
p walks([1][0])
