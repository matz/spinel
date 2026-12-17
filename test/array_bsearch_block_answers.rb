# A later probe can replace the candidate picked by an earlier one.
a = [1, 2, 3, 4, 5]
p a.bsearch { |x| a[2] = 9 if x == 2; x >= 3 }

# A next can answer nil (continue right) or true (remember the index)
# even when the last expression of the block is an Integer.
b = [1, 2, 3, 4, 5]
p b.bsearch_index { |x| next nil if x < 4; 4 - x }
p b.bsearch_index { |x| next true if x >= 4; 1 }
p b.bsearch { |x| puts x }

# Complex answers use <=> with zero. Non-real answers cannot be ordered.
p b.bsearch { 0i }
p b.bsearch_index { |x| Complex(4 - x, 0) }
begin
  p b.bsearch { 1i }
rescue ArgumentError => e
  p e.message
end

# A later assignment makes these receivers boxed. Read both the next
# probe and the final answer from the original Array across yields.
c = [1, 2, 3, 4, 5]
p c.bsearch { |x| c[2] = 9 if x == 2; x >= 3 }
# The Range alternatives of the same boxed call must also return boxes.
p c.bsearch { break }
p c.bsearch { |x| break "early" if x < 0; x > 10 }
p c.bsearch_index { |x| c.bsearch { |y| break :ok if y == 2; true }; x >= 2 }
c = "done"
p c
d = [1, 2, 3, 4, 5]
p d.bsearch_index { |x| d[1] = 8 if x == 3; x >= 3 }
d = "done"
p d
