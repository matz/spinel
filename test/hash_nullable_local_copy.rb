# Local copies (`copy = h`) of Hash locals widened by nullable literals or
# widened method returns must widen alongside their source local, while a copy
# destination with other writes stays narrow so types remain consistent.
def ni(x)
  x == 0 ? nil : x
end

def make_lit_hash(x)
  { 1 => ni(x), 2 => ni(5) }
end

def make_store_hash(xs)
  seen = {}
  xs.each_with_index { |x, i| seen[ni(x)] = i }
  seen
end

# Hash literal local + copy + block iteration
h1 = { 1 => ni(0), 2 => ni(5) }
c1 = h1
p [c1[1], c1[2]]
c1.each { |k, v| p [k, v] }

# Widened method return local + copy + block iteration
h2 = make_lit_hash(0)
c2 = h2
p [c2[1], c2[2]]
c2.each { |k, v| p [k, v] }

# Store-widened method return local + copy + block iteration
h3 = make_store_hash([0, 3])
c3 = h3
p [c3[nil], c3[3]]
c3.each { |k, v| p [k, v] }

# Copy local that also receives a distinct Hash stays consistent (no widen)
h4 = { 1 => ni(1) }
c4 = { 2 => 3 }
c4 = h4
p c4[1]

# Copies inside discarded `if` branches still widen with the source local
h5 = { 1 => 2 }
h5[ni(0)] = 3
if ARGV.size == 0
  c5 = h5
else
  c5 = h5
end
p [c5[nil], c5[1]]

# Second Hash literal reaching the same widened kind with a nullable value
# still widens each_value block parameters
def nf(x)
  x == 0 ? nil : 1.5
end
h6 = { nf(0) => 1 }
if ARGV.size == 0
  h6 = { 1.5 => ni(0) }
end
h6.each_value { |v| p v }

# Copy write whose expression value is returned must not widen past caller return type
def copy_as_return(x)
  h = { 1 => ni(x) }
  c = h
end
p copy_as_return(5)[1]

# Two answered Hash locals in the same method both widen with its return
def branch_store_hash(cond, x)
  if cond
    a = {}
    a[ni(x)] = 1
    a
  else
    b = {}
    b[ni(x)] = 2
    b
  end
end
bh = branch_store_hash(false, 0)
p bh[nil]
