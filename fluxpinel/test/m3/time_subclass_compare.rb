# Comparisons of instances of subclasses of Time: Comparable's operators ask
# <=>, the class's own or Time's, also where the runtime compares them
def t(n); r = yield; puts "#{n}: #{r.inspect}"; rescue StandardError => e; puts "#{n}: #{e.class}: #{e.message}"; end
class Z < Time; end
t("in arrays") { [[Z.at(1)] == [Z.at(1)], [Z.at(1)] != [Z.at(1)], [Z.at(1)].include?(Z.at(1)), [Z.at(1)].index(Z.at(1)), [Z.at(1)].rindex(Z.at(1)), [Z.at(1)].count(Z.at(1)), [Z.at(1)].member?(Z.at(1))] }
t("in hashes") { [{ a: Z.at(1) } == { a: Z.at(1) }, { a: Z.at(1) }.value?(Z.at(1)), { a: Z.at(1) }.key(Z.at(1))] }
t("lookups") { [[Z.at(1), 2].delete(Z.at(1)).to_i, [[Z.at(1), 2]].assoc(Z.at(1)).size, [[2, Z.at(1)]].rassoc(Z.at(1)).size] }
t("case") { case [Z.at(1)] when [Z.at(1)] then 1 else 2 end }
t("unequal") { [[Z.at(1)] == [Z.at(2)], [Z.at(1)] == [Time.at(1)], [Time.at(1)] == [Z.at(1)], [Z.at(1)] == [1], Z.at(1) == 1, [Z.at(1)] == [nil]] }
t("order") { [[Z.at(2), Z.at(1)].sort.map(&:to_i), [Z.at(2), Z.at(1)].max.to_i, [Z.at(1)] <=> [Z.at(2)]] }
t("failed") { Z.at(1) < 5 }
t("bad clamp") { Z.at(1).clamp(Z.at(2), Z.at(0)) }
t("uninitialized") { [Z.allocate] == [Z.at(1)] }

class C < Time; def <=>(o) = o.is_a?(Integer) ? to_i <=> o : -super; end
t("own <=>") { [C.at(1) == 1, C.at(1) != 1, C.at(1) < 5, C.at(1) <= 0, C.at(1) > 5, C.at(1) >= 1] }
t("own <=> ranges") { [C.at(1).between?(0, 5), C.at(1).clamp(3, 5), C.at(1).clamp(0, 5).to_i] }
t("own <=> arrays") { [[C.at(1)] == [C.at(1)], [C.at(1)].include?(1), [C.at(1)] <=> [C.at(2)], [C.at(1), C.at(2)].sort.map(&:to_i), [C.at(1), C.at(2)].max.to_i] }

class N < Time; def <=>(o) = nil; end
t("nil <=>") { [N.at(1) == N.at(1), [N.at(1)] == [N.at(1)]] }

class Eq < Time; def ==(o) = false; end
t("own ==") { [Eq.at(1) == Eq.at(1), Eq.at(1) != Eq.at(1), Eq.at(1) < Eq.at(2), [Eq.at(1)] == [Eq.at(1)]] }
class Up < Time; def ==(o) = super; def <(o) = super; def <=>(o) = 0; end
t("super to <=>") { [Up.at(1) == 5, [Up.at(1)] == [5]] }
class Native < Time; def ==(o) = super; def <(o) = super; end
t("super to Time") { [Native.at(1) == Native.at(1), [Native.at(1)] == [Native.at(1)], Native.at(1) == Native.at(2), Native.at(1) < Native.at(2)] }
