# tap on a fresh String whose block takes it through an optional parameter,
# and tap given an argument (ArgumentError, after the argument ran).
x = +"a"
r = x.dup.tap { |s = nil| s << "!" }
p [x, r]
r = (x + "b").tap { |s = nil| s.concat("?") }
p [x, r]
p x.upcase.tap { |s = nil| s << "1" }.tap { |s = nil| s << "2" }
def mk = +"q"
p mk.tap { |s = nil| s << "3" }
l = -> { x.dup.tap { |s = nil| s << "L" } }
p l.call
events = []
begin
  got = (+"fresh").tap((events << :argument; 42)) { |s = nil| events << :called; s << "!" }
  p got
rescue ArgumentError
  p :arity
end
p events
