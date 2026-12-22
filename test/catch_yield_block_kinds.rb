# catch(:tag) { yield } answers each call's own block value: the blocks of
# different calls may answer different kinds.
def try
  r = catch(:t) { yield }
  p r
end
try { -3 }
try { "a" }
try { [1] }
try { throw :t, 1.5 }
try { throw :t }

class Runner
  def go
    @last = catch(:halt) { (yield self) }
    @last
  end
  attr_reader :last
end
r = Runner.new
p r.go { |x| 1 }
p r.go { |x| { a: 1 } }
p r.last
def pick
  if (v = catch(:t) { yield }) then p v else p :none end
end
pick { false }
pick { "x" }
