# A Method of !, !~ and === on a value of any builtin class, and one by a name
# the run time gives: BasicObject's and Kernel's, as CRuby has them.
v = [[3, 1, 2], 0][ARGV.size]
p((v.method(:!).call rescue $!.class))
p((v.method(:==).call([3, 1, 2]) rescue $!.class))
p((v.method(:!=).call(1) rescue $!.class))
p((v.method(:frozen?).call rescue $!.class))
p((v.method(:size).call rescue $!.class))
w = [3, 1]
p w.method(:!).call, w.method(:===).call([3, 1]), "a".method(:!~).call(/b/)
p((v.method(:===).call([3, 1, 2]) rescue $!.class))
p nil.method(:!).call, 5.method(:!).call
p w.method([:!, :itself][ARGV.size]).call
p "a".method([:!~, :itself][ARGV.size]).call(/b/)
