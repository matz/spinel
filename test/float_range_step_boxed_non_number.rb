# A Float Range stepped by a value the compiler holds boxed: a value that is
# no number is the failed coerce, named as CRuby names it.
p(((1.0..9.0).step("x").to_a rescue $!.message))
p(((1.0..9.0).step([1]).to_a rescue $!.message))
p(((1.0..9.0).step(nil).to_a rescue $!.message))
p(((1.0..9.0).step(:s).to_a rescue $!.message))
b = [1, "x"][1]
p(((1.0..9.0).step(b).to_a rescue $!.message))
b = [1, [2]][1]
p(((1.0..9.0).step(b).to_a rescue $!.message))
b = [1, nil][1]
p(((1.0..9.0).step(b).to_a rescue $!.message))
b = [1, 2.0][1]
p(((1.0..3.0).step(b).to_a rescue $!.message))
b = "x"
p(((1.0..9.0).step(b).to_a rescue $!.message))
b = ["a"] if ARGV.size > 99
