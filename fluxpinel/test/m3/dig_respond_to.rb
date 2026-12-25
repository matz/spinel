# dig of an element whose respond_to? says yes with no dig behind it
def t = p((yield rescue [$!.class, $!.message]))
class Yes; def respond_to?(*) = true; end
class Yes1; def respond_to?(m) = true; end
class Dig; def dig(*a) = a; end
class DigNo; def dig(*a) = a; def respond_to?(*) = false; end
class Mm; def respond_to?(*) = true; def method_missing(m, *a) = [m, a]; end
class Mm2; def respond_to_missing?(*) = true; end
class Mm3; def respond_to_missing?(*) = true; def method_missing(m, *a) = [m, a]; end
class Priv; private def dig(*a) = a; end
class YesPriv; def respond_to?(*) = true; private def dig(*a) = a; end
St = Struct.new(:a) { def respond_to?(*) = true }
class YA < Array; def respond_to?(*) = true; end
o = Object.new; def o.dig(*a) = [:s, a]; def o.respond_to?(*) = true
[Yes.new, Yes1.new, Dig.new, DigNo.new, Mm.new, Mm2.new, Mm3.new, Priv.new, YesPriv.new, St.new([1, 2]), YA[1, 2], o, 5, "s", nil, Yes].each do |v|
  t { [v].dig(0, 0) }
  t { {k: v}.dig(:k, 0) }
end
