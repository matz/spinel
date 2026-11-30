# loop's value when its break takes a splat or several values: the Array
# they build.
a = loop do break *[1, 2]; end
p a
b = loop do break 3, 4 end
p b
xs = [7]
c = loop do break *xs end
p c
d = loop do break 9 end
p d
