# Top-level loops in a required file: bounded accumulators stay unboxed while
# wide seeds, unreset outer loops, and negative counters promote to Bignum.
acc = 0
i = 0
while i < 4
  acc = (acc << 8) + 1
  i += 1
end

seed_acc = 1 << 50
k = 0
while k < 4
  seed_acc = (seed_acc << 8) + 1
  k += 1
end

outer_acc = 0
o = 0
while o < 3
  m = 0
  while m < 4
    outer_acc = (outer_acc << 8) + 1
    m += 1
  end
  o += 1
end

j = -8
neg_acc = 0
while j < 4
  neg_acc = (neg_acc << 8) + 1
  j += 1
end

puts acc
puts seed_acc
puts outer_acc
puts neg_acc
