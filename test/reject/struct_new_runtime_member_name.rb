# Struct.new with a member name only the run time knows: the argument is not
# a Symbol the compiler can compute, so the class would have one member fewer
# than the program asks for. It is refused at compile time, as the splat of
# a list the compiler cannot read is. A name it can compute
# (`[:x, 1][0]`, a local whose every write is one Symbol) works.
m = :x
m = nil if ARGV.size > 99
P = Struct.new(m, :y)
p P.new(1, 2)
