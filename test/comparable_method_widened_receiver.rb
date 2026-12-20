# A method the program adds to Comparable, called on a local that held one
# of the Comparable builtins first and may hold an Array too (by a write the
# run does not reach): the builtin's value takes the method, the Array
# raises NoMethodError.
module Comparable
  def mark(x) = "m#{x}"
  def tag = "t"
end

r = 1r / 3
p r.mark(1), r.tag
r = [] if ARGV.size > 99

s = "s"
p s.mark(2)
s = [] if ARGV.size > 99

i = 3
p i.mark(3)
i = [] if ARGV.size > 99

t = Time.at(0)
p t.mark(4)
t = [] if ARGV.size > 99

a = []
p((a.mark(5) rescue $!.class))
a = 2r if ARGV.size > 99
