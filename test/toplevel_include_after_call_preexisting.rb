module A; def who = "A"; end
module B; def who = "B"; end
include A
def ask = who
puts ask
include B
puts ask
