# An instance of the program's Array, Hash or String subclass, held in a
# boxed slot (an element of a mixed Array, a try_convert result, a Hash
# value), prints with its class's own inspect or to_s.
class A1 < Array; def to_s = "A1s"; end
class A2 < Array; end
class A3 < Array; def inspect = "A3<" + super + ">"; end
class H1 < Hash; def inspect = "H1:#{size}"; end
class H2 < Hash; def to_s = "H#{size}"; end
class S1 < String; def inspect = "S1(" + super + ")"; end
class S2 < String; def to_s = "S2s"; end
class S3 < String; def inspect = 42; end

xs = [A1.new([1]), A2.new([2]), A3.new([3, [4]]), H1.new, S1.new("q"), S2.new("r"), 7, nil]
p xs
puts xs.inspect
puts xs.to_s
p({a: A3.new([1]), b: S1.new("z")})
xs.each { |x| puts "#{x}" }
xs.each { |x| puts x.to_s }
xs.each { |x| puts x.inspect }

t = A3.new([1, 2])
p [t, 1, "s"].first
p [t]
p [A3.new([A3.new([1])])]

p Array.try_convert(A3.new([1, 2]))
p String.try_convert(S1.new("x"))

h = H2.new
h[1] = 2
puts h
puts "#{h}"
y = [H2.new, 1].first
puts y
puts "#{y}"

# pp lays out an Array or a Hash by its pretty_print, not by inspect
pp [A3.new([5]), H1.new, S1.new("v")]

p [S3.new("w")]

# a to_s that gives no String: the object prints as #<T:0x...>
class H5 < Hash; def to_s = nil; def inspect = :sym; end
class H6 < Hash; def to_s = 5; end
h5 = [H5.new, 1].first
h6 = [H6.new, 1].first
puts format("%s", h5).sub(/0x\h+/, "X")
puts [h5, 2].join(",").sub(/0x\h+/, "X")
puts "#{h5}".sub(/0x\h+/, "X")
p h5

# puts converts by to_ary first: a Hash subclass's to_ary wins over its to_s
class H7 < Hash
  def to_ary = ["line"]
  def to_s = "hash"
end
puts [H7.new, 1]
puts [H7.new, 0].first
class H8 < Hash; def to_ary = 5; end
begin
  puts [H8.new, 1].first
rescue TypeError => e
  puts e.class
end
