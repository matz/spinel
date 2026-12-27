# frozen_string_literal: true
# Regression test for emit_array_mutate_stmt_body refactoring:
# splat push GC rooting for receiver and source arrays, cached-header numeric
# aset fast paths (plain, nilable, promoted), and Hash#store / Array#[]= order.

def make_str_arr
  ["a" + "1"]
end

def make_poly_src
  GC.start
  arr = []
  50.times { |i| arr << "s_#{i}" }
  arr
end

# Fresh receiver + fresh poly/typed splat source across allocations
sa = make_str_arr
sa.push(*make_poly_src)
puts "str_splat=#{sa.length}:#{sa.first}:#{sa.last}"

ia = [1, 2]
ia.push(*(3..6).to_a)
p ia

pa = [1, "x"]
pa.push(*[2, "y"])
p pa

# Cached-header loop aset (plain, nilable, promoted int)
nums = [0, 0, 0, 0]
i = 0
while i < nums.length
  nums[i] = i * 10
  i += 1
end
p nums

nil_nums = [1, 2, 3]
h = { a: 99 }
j = 0
while j < nil_nums.length
  nil_nums[j] = (j == 1 ? h[:miss] : h[:a])
  j += 1
end
p nil_nums

flts = [0.0, 0.0]
k = 0
while k < flts.length
  flts[k] = k + 0.5
  k += 1
end
p flts

# Hash store and clear
hm = {}
hm.store("k1", 10)
hm["k2"] = 20
p [hm["k1"], hm["k2"]]
pa.clear
p pa
