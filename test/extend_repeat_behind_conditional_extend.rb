# A module extended again behind a conditional extend of it is on the chain once.
module R; def f = "R>" + super; end
module S; include R; def f = "S>" + super; end
module Q; def f = "Q>" + super; end
module P; def f = "P"; end
class C1; extend P; extend R if ARGV.empty?; extend Q; extend R if ARGV.size > 0; extend R; end
class C2; extend P; extend R if ARGV.size > 0; extend Q; extend R if ARGV.size > 0; extend R; extend R; end
class C3; extend P; extend R if ARGV.size > 0; extend Q; extend R; extend S; end
class C4; extend P; extend R if ARGV.empty?; extend Q; extend R; extend S; end
class C6; extend P; extend R if ARGV.size > 0; extend Q; end
C6.extend(R)
puts C6.f
C6.extend(R)
puts C6.f
puts C1.f, C2.f, C3.f, C4.f
