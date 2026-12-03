# A call on a receiver that may be nil runs its arguments in order: a
# splat's statements after the arguments ahead of it, and a variable read
# before a later argument rebinds it.
log = []
a = []
a = nil if ARGV.size > 99
a.push((log << 1; :a), *(log << 2; [:b]))
p log, a

log = []
a.unshift((log << 1; :u), *(log << 2; [:v]))
p log, a

log = []
a.insert(1, (log << 1; :i), *(log << 2; [:j]))
p log, a

log = []
a.append((log << 1; :p), *(log << 2; [:q]), (log << 3; :r))
p log, a

def tail(b, s) = b.push(s, (s = +"new"; "w"))
b = ["x"]
b = nil if ARGV.size > 99
p tail(b, +"old")

def tail_append(b, s) = b.append(s, (s = +"new"; "w"), s)
p tail_append(["y"], +"old")

class Box
  def initialize = @s = +"old"
  def run(b) = b.push(@s, (@s = +"new"; "w"))
end
c = ["z"]
c = nil if ARGV.size > 99
p Box.new.run(c)

d = [1]
d = nil if ARGV.size > 99
d.push(d.size, d.size, (d.size + 10))
p d
