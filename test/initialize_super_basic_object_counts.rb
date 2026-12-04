# An initialize whose super no ancestor of the program's answers reaches
# BasicObject#initialize, which takes no arguments: a super that passes
# any raises ArgumentError ("wrong number of arguments (given 1,
# expected 0)"), as in CRuby, before the rest of the initialize runs. A
# count the run gives (a splat, a bare super forwarding a rest or
# keywords) is checked when it runs: none is the no-op.
def eff(x) = (puts "eff #{x}"; x)
class IS1; attr_reader :a; def initialize(a) = (super(a); @a = a); end
class IS2; def initialize(a, b) = super; end
class IS3; attr_reader :a; def initialize(*a) = (super; @a = a); end
class IS4; attr_reader :a; def initialize(*a) = (super(*a); @a = a); end
class IS5; def initialize(a, k: 1) = super; end
class IS6; attr_reader :o; def initialize(**o) = (super; @o = o); end
module ISM; def hi = 1; end
class IS7; include ISM; def initialize(a) = super; end
class IS8; attr_reader :a; def initialize(a) = (super; @a = a); end
class IS9 < IS8; def initialize(a) = super; end
class IS10; attr_reader :c; def initialize(c) = (super(); @c = c); end
class IS11 < IS10; def initialize(c) = super(c * 2); end
class IS12; def initialize(a) = super(a, a); end
class IS13; def initialize(a) = super(eff(a)); end
class IS14; attr_reader :v; def initialize(a) = @v = (a > 0 ? super(a) : 7); end
class IS15; def initialize(a, &b) = super(a, &b); end
class IS16; def initialize(a) = [1].each { super(a) }; end
class IS17; attr_reader :v; def initialize(a) = (@v = super(*a)); end
module ISP; def initialize(a) = super; end
class IS18; prepend ISP; attr_reader :a; def initialize(a) = (super(); @a = a); end
class IS19; prepend ISP; end
class IS20; attr_reader :r; def initialize(a) = (@r = a ? super(a) : super()); end
class IS21; attr_reader :a; def initialize(a = nil) = (a ? super(a) : super(); @a = a); end
class IS22; attr_reader :r; def initialize(a) = (@r = begin; super(a); rescue ArgumentError => e; e.message; end); end
class IS23; def initialize(*a) = super; end
class IS24 < IS23; def initialize(x, y) = super(x); end
class IS25 < IS24; def initialize(x) = super(x, x); end

p((IS1.new(1) rescue $!.message))
p((IS2.new(1, 2) rescue $!.message))
p IS3.new.a
p((IS3.new(1, 2) rescue $!.message))
p IS4.new.a
p((IS4.new(1) rescue $!.message))
p((IS5.new(1) rescue $!.message))
p((IS5.new(1, k: 2) rescue $!.message))
p IS6.new.o
p((IS6.new(a: 1) rescue $!.message))
p((IS7.new(1) rescue $!.message))
p((IS9.new(1) rescue $!.message))
p IS11.new(1).c
p [(IS12.new(1) rescue $!.message), (IS12.new(2) rescue $!.class)]
p((IS13.new(1) rescue $!.message))
p((IS14.new(1) rescue $!.message))
p IS14.new(0).v
p((IS15.new(1) { 2 } rescue $!.message))
p((IS16.new(1) rescue $!.message))
p IS17.new([]).v
p((IS17.new([1]) rescue $!.message))
p IS18.new(5).a
p((IS19.new(5) rescue $!.message))
p((IS20.new(1) rescue $!.message))
p IS20.new(nil).r
p IS21.new.a
p((IS21.new(3) rescue $!.message))
p IS22.new(1).r
p((IS25.new(1) rescue $!.message))
p((IS1.send(:new, 1) rescue $!.message))
k = IS1
p((k.new(2) rescue $!.message))
