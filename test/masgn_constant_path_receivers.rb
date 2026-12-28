# The receivers of `recv::X` targets in a multiple assignment run first, left to right, and must be classes or modules.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message.sub(/0x\h+/, "XX")}"
end
module M; end
module N2; end
t("path order") { l = []; (l << :a; M)::A1, (l << :b; M)::B1 = (l << :c; 1), (l << :d; 2); [l, M::A1, M::B1] }
t("path one") { l = []; (l << :a; M)::A2, x = 1, 2; [l, M::A2, x] }
t("nested") { l = []; ((l << :a; M)::A3, y), z = [(l << :b; [1, 2]), 3]; [l, M::A3, y, z] }
t("splat") { l = []; (l << :a; M)::A4, *(l << :b; M)::B4 = 1, 2, 3; [l, M::A4, M::B4] }
t("splat array") { l = []; (l << :a; M)::A5, (l << :b; M)::B5 = *(l << :c; [1, 2]); [l, M::A5, M::B5] }
t("one value") { l = []; (l << :a; M)::A6, (l << :b; M)::B6 = (l << :v; :value); [l, M::A6, M::B6] }
def mod(l, x) = (l << x; M)
t("call recv") { l = []; mod(l, :a)::A7, mod(l, :b)::B7 = 1, 2; [l, M::A7, M::B7] }
t("post") { l = []; *r, mod(l, :a)::A8 = 1, 2, 3; [l, r, M::A8] }
t("mixed index") { l = []; h = {}; mod(l, :a)::A9, h[(l << :k; :k)] = 1, 2; [l, M::A9, h] }
t("mixed attr") { l = []; s = Struct.new(:v).new(0); mod(l, :a)::A10, (l << :s; s).v = (l << :r; 1), 2; [l, M::A10, s.v] }
t("raising value") { l = []; begin; mod(l, :a)::A11, x = (l << :r; raise "x"), 2; rescue; end; l }
t("not a module") { l = []; begin; (l << :a; 3)::A12, x = (l << :r; 1), 2; rescue TypeError => e; l << e.message; end; l }
t("single") { l = []; (l << :a; M)::A13 = (l << :r; 1); [l, M::A13] }
t("self") { l = []; module N2; self::X1, self::X2 = 1, 2; end; [N2::X1, N2::X2] }
t("plain") { M::A14, N2::B14 = 1, 2; [M::A14, N2::B14] }
t("top") { ::TOPA, ::TOPB = 1, 2; [TOPA, TOPB] }
t("value form") { l = []; r = (mod(l, :a)::C1, x = (l << :r; 1), 2); [l, r, M::C1, x] }
t("array value") { l = []; r = [4, 5]; mod(l, :a)::C2, mod(l, :b)::C3 = r; [l, M::C2, M::C3] }
t("strings") { l = []; r = %w[x y]; mod(l, :a)::C4, mod(l, :b)::C5 = r; [l, M::C4, M::C5] }
t("stored first") { l = []; begin; a, (l << :s; 3)::C6 = 1, 2; rescue TypeError => e; l << a << e.message; end; l }
t("literal") { begin; 3::C7, x = 1, 2; rescue TypeError => e; e.message; end }
t("nil recv") { begin; n = nil; n::C8, x = [1, 2]; rescue TypeError => e; e.message; end }
t("in a loop") { l = []; [[1, 2]].each { |r| mod(l, :a)::C9, mod(l, :b)::C10 = r }; [l, M::C9, M::C10] }
t("value form two") { l = []; r = (mod(l, :a)::D1, mod(l, :b)::D2 = *(l << :r; [1, 2])); [l, r, M::D1, M::D2] }
t("value form bad") { l = []; begin; r = ((l << :a; 3)::D3, x = 1, 2); rescue TypeError => e; l << e.message; end; l }
t("value form index") { l = []; h = {}; r = (mod(l, :a)::D4, h[(l << :k; :k)] = (l << :r; 1), 2); [l, r, M::D4, h] }
# (a receiver or index read before a later one rebinds its variable)
module M3; end
SV = Struct.new(:v)
t("rebound path") { n = [3, M][0]; (n::RA, (n = M; n)::RB = 1, 2) }
t("rebound path const") { M.const_defined?(:RA) }
t("rebound path ok") { n = M; m = M3; ((n::RC, (n = m; n)::RD = 1, 2)); [M::RC, m.equal?(n)] }
t("rebound recv") { a = [1, 2]; b = [3, 4]; x = a; r = (x[0], (x = b; x)[1] = 8, 9); [r, a, b] }
t("rebound index") { a = [1, 2, 3]; i = 0; r = (a[i], a[(i = 2; i)] = 8, 9); [r, a, i] }
t("rebound hash") { h = {}; g = {}; x = h; r = (x[:a], (x = g; x)[:b] = 8, 9); [r, h, g] }
t("rebound attr") { a = SV.new(1); b = SV.new(2); x = a; r = (x.v, (x = b; x).v = 8, 9); [r, a.v, b.v] }
t("rebound str key") { h = {}; k = "a"; r = (h[k], h[(k = "b"; k)] = 8, 9); [r, h] }
t("block assigned") { a = [1, 2]; b = [3, 4]; x = a; f = -> { x = b; 1 }; r = (x[0], x[f.call] = 8, 9); [r, a, b] }
t("no rebind") { a = [1, 2]; r = (a[0], a[1] = a[1], a[0]); [r, a] }
m = M
m::K2, x = Class.new, 1
p M::K2.name, x
