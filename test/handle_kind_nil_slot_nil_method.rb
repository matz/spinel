# A Random, Queue or Thread slot a write of the program leaves nil, where
# the program gives NilClass a method of the call's name: the call on the
# nil slot runs that method, as in CRuby, and the call on a handle runs the
# handle's own
class NilClass
  def seed = 99
  def size = 98
  def alive? = true
end
class H
  def initialize = (@r = Random.new(6); @q = Queue.new; @t = Thread.new { 1 }.join)
  def clear = (@r = nil; @q = nil; @t = nil)
  def go = [@r.seed.class, @q.size, @t.alive?]
end
h = H.new
p h.go
h.clear
p h.go
r = Random.new(7)
r = nil if ARGV.empty?
p r.seed
