# A lazy chain held in a local and walked by `each { }` as a statement, whose
# value nothing reads: the block runs on each item the stages pass.
rows = [1, 2].lazy.map { |x| x * 2 }
rows.each { |r| p r }

picked = [1, 2, 3].lazy.select { |x| x > 1 }
picked.each_with_index { |r, i| p [r, i] }

arrays = [1, 2].lazy.map { |x| [x] }
arrays.each { |r| r << 3; p r }
p arrays.to_a

def twice
  src = [3, 4]
  rows = src.lazy.map { |x| x * 2 }
  src << 5
  rows.each { |r| p r }
  rows.each { |r| p r + 1 }
end
twice

# the stages and the block take turns
steps = [1, 2].lazy.map { |x| puts "map #{x}"; x }.reject(&:zero?)
steps.each { |x| puts "each #{x}" }

# next, break and return, over a Range without an end
ends = (1..).lazy.map { |x| x * 3 }
ends.each { |x| next if x == 3; p x; break if x > 6 }
def first_over(n)
  sq = (1..).lazy.map { |x| x * x }
  sq.each { |x| return x if x > n }
  :none
end
p first_over(10)

# the chain through a second local, and in a block
again = rows.map { |x| x + 1 }
again.each { |r| p r }
2.times do |i|
  words = %w[a b].lazy.map { |w| w * (i + 1) }
  words.each { |w| puts w }
end

# the chain written in place
[5, 6].lazy.map { |x| x - 1 }.each { |x| p x }
