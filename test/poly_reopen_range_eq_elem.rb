# A reopened Range#== that the program calls only through an Array: the
# elements are Ranges of Floats and of Strings.
class Range; def ==(o) = true; end

p [1.0..2.0, 0] == [3.0..4.0, 0]
p ["a".."b", 0].index("c".."d")
p [1..2, 0].include?(5..6)
