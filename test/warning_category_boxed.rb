# Warning[] and Warning[]= take a Symbol held in a boxed value (an element of
# Warning.categories) and raise TypeError for another value, and
# Warning.categories returns a frozen Array
Warning.categories.each { |c| p Warning[c] }
p Warning.categories.frozen?
begin
  Warning.categories << :x
rescue => e
  p e.class, e.message
end
[1, "deprecated", nil, 1.5, true].each { |v| begin; Warning[v]; rescue => e; p [e.class, e.message]; end }
begin; Warning[1] = true; rescue => e; p [e.class, e.message]; end
begin; Warning[:nope]; rescue => e; p [e.class, e.message]; end
x = [:deprecated, 1][0]
Warning[x] = true
p Warning[x]
Warning.categories.each { |c| Warning[c] = false }
p Warning.categories.map { |c| Warning[c] }
p Warning[:experimental]
# a Symbol name with a NUL byte, and a category that must stay alive while
# the value is evaluated
begin
  Warning["deprecated\0x".to_sym] = true
rescue ArgumentError => e
  p e.message
end
y = ["deprecated\0x".to_sym, 1][0]
begin
  p Warning[y]
rescue ArgumentError => e
  p e.message
end
o = Object.new
begin
  Warning[o] = (Array.new(100_000) { |i| i.to_s }; GC.start; true)
rescue TypeError => e
  p e.message
end
begin
  p Warning[:"deprecated\0x"]
rescue ArgumentError => e
  p e.message
end
begin
  Warning[:"deprecated\0x"] = true
rescue ArgumentError => e
  p e.message
end
p Warning[:deprecated]
