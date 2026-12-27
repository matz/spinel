# puts writes a bare newline where its whole list is empty, not where one of the splats in it is.
def head(x, *rest) = puts(x, *rest)
def tail(*rest, x) = puts(*rest, x)
def through_kernel(x, *rest)
  Kernel.puts(x, *rest)
end
def two(a, b)
  puts(*a, *b)
end

head("one")
head("one", 2, [3, [4]])
tail("last")
tail(1, nil, "last")
through_kernel("k")
through_kernel("k", "l")
two([], [])
two([1], [])
two([], [2])
none = []
puts "x", *none, "y"
puts "x", *none, *none
puts(*none)
puts(*none, [])
puts "z", []
puts "end", *nil
r = [1].each { |n| puts n, *none }
p r
