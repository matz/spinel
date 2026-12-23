# A top-level def in an iterator's block that may run no time replaces
# the method only where the block ran: a bare call (no parentheses), one
# with parentheses, one in a method body, one in an interpolation and
# one in a block all answer the def that ran.

def f = 1
ARGV.each { def f = 2.5 }
p f
p f()

def g = 1
ARGV.each { |a| def g = 2 }
def k = g
p k
puts "g=#{g}"
[1, 2].each { p g }

def h = 1
[].each { def h = 2 }
p h
x = ARGV.map { def h = 3 }
p h, x

def m = 1
[1].each { def m = 4 }
p m
