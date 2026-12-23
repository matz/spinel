module M1; X = 1; end
module M3; X = 3; prepend M1; end
class C2; include M1; end
class C4 < C2; include M3; end
[C4].each { |k| p k::X }
