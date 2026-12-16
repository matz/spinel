# A later probe can replace the candidate picked by an earlier one.
a = [1, 2, 3, 4, 5]
p a.bsearch { |x| a[2] = 9 if x == 2; x >= 3 }

# A next can answer nil (continue right) or true (remember the index)
# even when the last expression of the block is an Integer.
b = [1, 2, 3, 4, 5]
p b.bsearch_index { |x| next nil if x < 4; 4 - x }
p b.bsearch_index { |x| next true if x >= 4; 1 }
p b.bsearch { |x| puts x }
