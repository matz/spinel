# spinel: int64
# The step after the last pass must not increment the largest Integer.
b = 9223372036854775807
n = 0
for i in (b - 1)..b
  n += 1
  break if n > 2
  next
end
p n, i

for k, v in 9223372036854775807..9223372036854775807
  p k, v
  break if k < 0
end

for j in (b - 1)...b
  p j
end

# Evaluate each end once, in source order.
def bound(x)
  p x
  x
end
for x in bound(2)..bound(1)
  p x
end

begin
  for x in [1.5, 2][0]..bound(3)
    p x
  end
rescue TypeError => e
  p e.message
end

ends = [5r/2, 6r/2, "s"]
for x in 1..ends[0]
  p x
end
for x in 1...ends[0]
  p x
end
for x in 1...ends[1]
  p x
end

begin
  for x in [1][3]..ends[2]
    break
  end
rescue TypeError => e
  p e.message
end
