# An attribute write of a sequence answering nil, `h.r = (puts "w"; nil)`,
# into a String-or-nil attribute, through a receiver that may be nil, runs
# the sequence once: the nil test runs it ahead, and the store takes nil.
class H
  attr_accessor :r
end
h = H.new
h.r = (puts "w"; nil)
p h.r
x = (h.r = (puts "v"; nil))
p x, h.r
h.r = (puts "u"; "s")
p h.r
h.r = "zz" if ARGV.size > 99
h = nil if ARGV.size > 99
