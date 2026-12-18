# spinel: int64
# A for loop over an inclusive Integer Range ending at 2**63-1 stops after
# the last element, as each does.
b = ARGV.empty? ? 9223372036854775807 : 3
for i in (b - 1)..b
  p i
end
p i
n = 0
for i in (b - 2)..b do n += 1; next if n == 1; end
p n
r = (b - 1)..b
n = 0
for i in r
  n += 1
  break if n > 10
end
p n
for i in 1..2.5 do p i end
for i in 3...3 do p i end
for i in 3..2 do p i end
p i
x = [b - 1, nil][ARGV.size]
n = 0
for i in x..b
  n += 1
  break if n > 10
end
p n
m = 0
for i in 1.. do m += 1; break if m == 3 end
p [m, i]
