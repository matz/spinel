# A Kernel function's Method held where no call site is traced takes
# whatever count a call gives it.
p (nil; method(:Integer)).call("ff", 16)
p [method(:Integer)][0].call("ff", 16)
p (ARGV.size > 99 ? nil : method(:Integer)).call("ff", 16)
p [method(:Integer)][0].call("12")
p [method(:Float)][0].call("1.5")
p [method(:format)][0].call("%d-%s", 1, "a")
