# An Integer or Float array's `each` in a loop that caches its header reads
# each element in place, as a `while` below the array's length does: the
# walk's bound is the cached length, and an in-range read is that element.
# A slot that can hold nil still reads the element's nil, and a body that
# shrinks or grows the array walks it as CRuby does.

#: (Array[Integer], Array[Integer], Array[Integer], Array[Float]) -> void
def fill_hist(rows, cols, bins, hist)
  r = 0
  while r < rows.length
    row = rows[r]
    cols.each do |k|
      hb = bins[row * 4 + k]
      hist[k * 4 + hb] += 1.0
    end
    r += 1
  end
end

#: (Array[Float], Array[Float]) -> Float
def dot_rows(ws, xs)
  s = 0.0
  i = 0
  while i < 3
    ws.each { |w| s += w * xs[i] }
    i += 1
  end
  s
end

rows = [0, 1, 2, 3, 4]
cols = [0, 1, 2, 3]
bins = Array.new(20) { |k| (k * 7) % 4 }
hist = Array.new(16, 0.0)
3.times { fill_hist(rows, cols, bins, hist) }
p hist
p dot_rows([0.5, 1.5, 2.5], [1.0, 2.0, 3.0])

# a gap a write past the end leaves reads nil
gaps = [1, 2]
gaps[4] = 5
seen = []
i = 0
while i < 2
  gaps.each { |g| seen << g }
  i += 1
end
p seen

# the body shrinks the array: the walk stops at its new end
shr = [1, 2, 3, 4, 5, 6]
got = []
j = 0
while j < 1
  shr.each { |v| got << v; shr.pop if v == 2 }
  j += 1
end
p got, shr

# the body grows the array: the walk reaches the new elements
grw = [1, 2, 3]
out = []
grw.each { |v| out << v; grw << v * 10 if v < 3 }
p out, grw
