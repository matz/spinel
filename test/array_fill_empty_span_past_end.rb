# An empty fill span that starts past the end still grows the Array to its start
p [5].fill(0, 2...)
p [5].fill(0, 1..)
p [5].fill(0, 3...3)
p [5].fill(0, 3, 0)
p [5].fill(0, 3..4)
p [5, 6].fill(0, 4..)
p [5].fill(nil, 2..)
p [1.5].fill(0.0, 2..)
p ["a"].fill("z", 2..)
p [:a].fill(:b, 2..)
p [[1]].fill([2], 2..)
p [1, "a"].fill(0, 3..)
p [5].fill(4..) { |i| i * 10 }
p [5].fill(3, 0) { |i| i * 10 }
p [5].fill(2..3) { |i| i * 10 }
p ["a"].fill(2...) { |i| i.to_s }
p [1, "a"].fill(3..) { 0 }
a = [5]
p a.fill(1..2) { a.size }
def fill_boxed(a)
  a.fill(0, 2...)
end
p fill_boxed([5]); p fill_boxed(["a"]); p fill_boxed([1.5])
def fill_boxed_block(a)
  a.fill(2...) { |i| i }
end
p fill_boxed_block([5]); p fill_boxed_block([1.5]); p fill_boxed_block([1, "x"])
def fill_boxed_block_sym(a)
  a.fill(2...) { :z }
end
p fill_boxed_block_sym([:a]); p fill_boxed_block_sym(["a"])
p(([5].freeze.fill(3...) { 1 } rescue $!))
