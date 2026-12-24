module M1; X = 1; end
module M3; include M1; end
class C1; X = 100; include M3; end
class C2 < C1; prepend M3; end
[C1, C2].each { |k| p k::X }
m = C2
p m::X
