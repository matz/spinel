# throw read as a value (in an interpolation, an Array, an operand): the C
# builds and the catch answers the thrown value.
p(catch(:x) { "#{throw :x, 1}" })
p(catch(:y) { [1, throw(:y, :two)] })
p(catch(:z) { 1 + throw(:z, 3) })
x = catch(:w) { s = "a" + throw(:w, "b"); s }
p x
