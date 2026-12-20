# A def under a condition in the block of an iterator call that is an
# argument (p(x.each { ... })) is a version that may not run, as one in
# a statement or a written value is.
def run = yield
run { p([3, 1].dup.map! { |q| (def run = 2.5) if ARGV.size > 99; q * 2 }) }
def two = 1
x = [3, 1]
p(x.each { |q| (def two = 2.5) if ARGV.size > 99 })
p two
def three = :a
[x.map { |q| (def three = :b) if q > 2; q }].size
p three
p run { 7 }
p :done
