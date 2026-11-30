# proc(&l) and Proc.new(&l) of a lambda or a proc held in a boxed slot answer
# it as it is: a lambda stays one.
plus = ->(x, y) { [x, y] }
plus = nil if ARGV.size > 99
pr = proc(&plus)
p pr.lambda?
p((pr.call([1, 2]) rescue $!.class))
pn = Proc.new(&plus)
p pn.lambda?
q = proc { |a| a * 2 }
q = 3 if ARGV.size > 99
r = proc(&q)
p r.lambda?, r.call(4)
