# `cols.length.times { |e| ... cols[e] ... }` as the inner loop of a nest is
# the proved `while e < cols.length`: it reads cols[e] where the header holds
# it, untested, and leaves its safepoint poll to the enclosing loop. A body
# that may shrink cols, moves e, or holds a block keeps the loop as it was.

def fill(rows, cols, h)
  i = 0
  while i < rows.length
    r = rows[i]
    cols.length.times do |e|
      h[cols[e]] += r
    end
    i += 1
  end
  h
end

def weigh(rows, f)
  s = 0.0
  i = 0
  while i < rows.length
    r = rows[i]
    f.length.times { |e| s += f[e] * r }
    i += 1
  end
  s
end

def first_over(rows, cols)
  hits = 0
  i = 0
  while i < rows.length
    cols.length.times do |e|
      break if cols[e] > rows[i]
      hits += 1
    end
    i += 1
  end
  hits
end

# pops under the loop: the reads past the new end are nil
def popping(rows, cols)
  out = []
  i = 0
  while i < rows.length
    cols.length.times do |e|
      out << cols[e].inspect
      cols.pop if e == 0
    end
    i += 1
  end
  out.join(",")
end

# moves the index past the end
def shifted(rows, cols)
  out = []
  i = 0
  while i < rows.length
    cols.length.times do |e|
      e += 1
      out << cols[e].inspect
    end
    i += 1
  end
  out.join(",")
end

# a block in the body
def pairs(rows, cols)
  s = 0
  i = 0
  while i < rows.length
    cols.length.times do |e|
      cols.each { |g| s += cols[e] * g }
    end
    i += 1
  end
  s
end

p fill([1, 2], [0, 2, 3], Array.new(4, 0))
puts weigh([1, 2], [0.5, 1.5])
puts first_over([2, 5], [1, 3, 4, 6])
puts popping([1, 2], [10, 20, 30])
puts shifted([1], [4, 5, 6])
puts pairs([1, 2], [1, 2, 3])
t = Thread.new { 1 }
t.join
