# A proc chosen by a condition (`c ? ->{ 1 } : ->{ x }`) answers what
# either arm answers. It was left out of the join a parameter makes of the
# procs it is handed, so `pr.call` was read at the type another call's proc
# answers: a Hash of another form was copied into the slot (a store through
# the ivar did not reach the caller's Hash), and an Integer read as nil.
class Box2t
  def initialize(pr)
    @h = pr.call
  end
  def h = @h
end
x = {}
f = ARGV.size > 5 ? -> { 1 } : -> { x }
b = Box2t.new(f)
b.h["k"] = "v"
p x, b.h, b.h.equal?(x)
g = -> { {"x" => "y"} }
p Box2t.new(g).h
n = Box2t.new(ARGV.size > 5 ? -> { {} } : -> { 1 })
p n.h
u = unless ARGV.empty? then -> { "s" } else -> { :sym } end
p Box2t.new(u).h
