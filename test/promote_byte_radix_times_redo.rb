# spinel: int64
# A literal `times` whose body redoes runs the body more often than its
# count, so a byte-radix step in it grows past the trips the count allows
n = 0
again = true
7.times do
  n = n * 256 + 255
  if again
    again = false
    redo
  end
end
p n
m = 0
4.times { m = m * 256 + 255 }
p m, m == 2**32 - 1
