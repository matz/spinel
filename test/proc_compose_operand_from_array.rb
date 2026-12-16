# Proc#<< and Proc#>> with an operand read out of an Array (or a value
# only the run time holds) hand a String through the receiver as it is.
tw = proc { |s| s * 2 }
p (tw << [proc { |s| s.succ }].last).call("a")
su = proc { |s| s.succ }
p (tw >> [su].last).call("a")
a = [su]
p (tw << a[0]).call("b")
x = [1, su].last
p (tw >> x).call("c")
p (tw << (ARGV.empty? ? su : 1)).call("d")
inc = proc { |n| n + 1 }
p (inc << [proc { |n| n * 3 }].last).call(3)
l = lambda { |s| s.upcase }
p (l >> [proc { |s| s + "!" }].first).call("hi")
