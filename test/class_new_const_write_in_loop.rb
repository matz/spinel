# A constant written Class.new or Module.new with no block inside a loop
# is that class or module, as one written outside it is.
class K; def mix = :mix; end
i = 0; while i < 1 do i += 1; F = Class.new(K) end
p F.new.mix, F.superclass
j = 0
until j >= 1
  j += 1
  G = Class.new
  M = Module.new
end
p G.new.class, M.class
module N; end
[1].each { N::H = Class.new(K) }
p N::H.new.mix, N::H.name
