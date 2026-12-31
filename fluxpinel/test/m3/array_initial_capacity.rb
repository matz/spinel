def tail(_, *a, _) = a

[0, 1, 7, 8, 9, 17, 18, 33, 124, 125, 301].each do |n|
  values = (0...n).to_a
  literal = eval("[#{values.join(",")}]")
  arrays = [literal, tail(:a, *values, :b), Array[*values], Array.new(n) { |i| i }, [*values]]
  GC.start
  result = arrays.map do |a|
    a << "last"
    a.shift
    a.unshift("first")
    [a.size, a.first, a.last]
  end
  p result.uniq
end
p Array.new(2_000_000) { break :early }
p proc { |a, *rest, z| [a, rest, z] }.call
