# puts of an Array that holds itself prints its other elements and one `[...]`
# line where it meets itself, as CRuby does. The Array statement walked the
# elements without marking the Array as being printed, so the boxed element
# printed the elements once more before the guard caught the second visit.

b = [1]
b << b
puts b

a = [1, [2]]
a[1] << a
puts a

c = ["x", :y]
c << c
c << 3
puts c
