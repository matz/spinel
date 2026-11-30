# A call before a class's own later def, of a name a module's def brings
# where a raise ahead of it in a rescued begin may cut it short: the
# include's copy and the class's defs are two histories of the name, and
# where neither has run the call raises NoMethodError, as CRuby's does.
# Each module below has a def that does not run (Gone*, behind a raise
# that runs) and one that does (Kept*, behind one that does not).

module GoneL; end
module GoneR; end
module KeptL; end
class Two; include GoneL; include GoneR; end
class TwoKept; include KeptL; include GoneR; end
begin
  z = [(raise "x" if ARGV.empty?), (module GoneL; def chosen = 1; end; 0)]
rescue
end
begin
  z = [(raise "x" if ARGV.size > 3), (module KeptL; def chosen = 1; end; 0)]
rescue
end
p((Two.new.chosen rescue $!.class), (TwoKept.new.chosen rescue $!.class))
module GoneR; def chosen = 2; end
p Two.new.chosen, TwoKept.new.chosen

# the class's own def, then a reopening's
module GoneM; end
class Own; include GoneM; end
begin
  z = [(raise "x" if ARGV.empty?), (module GoneM; def mark = 1; end; 0)]
rescue
end
p((Own.new.mark rescue $!.class))
class Own; def mark = 2; end
p Own.new.mark
class Own; def mark = 3; end
p Own.new.mark

# a class's def whose super reaches the copy, and a subclass's
module GoneS; end
class WithSuper; include GoneS; end
class Below < WithSuper; end
begin
  z = [(raise "x" if ARGV.empty?), (module GoneS; def climb = 1; end; 0)]
rescue
end
p((WithSuper.new.climb rescue $!.class), (Below.new.climb rescue $!.class))
class WithSuper; def climb = [2, (super rescue :none)]; end
class Below; def climb = [:b, super]; end
p WithSuper.new.climb.first, Below.new.climb.first

# a boxed receiver, a call in a method body and a bare call, two calls
# in one statement, a block, the presence readers
module GoneB; end
class Boxed
  include GoneB
  def ask = (pick rescue $!.class)
end
class Other; def pick = :o; end
begin
  z = [(raise "x" if ARGV.empty?), (module GoneB; def pick = 1; end; 0)]
rescue
end
def outer(o) = (o.pick rescue $!.class)
o = [Boxed.new, Other.new, nil][ARGV.size]
b = Boxed.new
p((o.pick rescue $!.class), outer(b), b.ask)
p [(b.pick rescue 0), (b.pick rescue 0)], [1, 2].map { (b.pick rescue $!.class) }
p b.respond_to?(:pick), Boxed.method_defined?(:pick)
class Boxed; def pick(a = 5) = a; end
p o.pick, outer(b), b.ask, b.pick(7), b.respond_to?(:pick)

# three histories: three modules, the nearest's def last, with super
module G1; end
module G2; end
module G3; end
class Three; include G1; include G2; include G3; end
begin
  z = [(raise "x" if ARGV.empty?), (module G1; def deep = 1; end; 0)]
rescue
end
p((Three.new.deep rescue $!.class))
module G2; def deep = 2; end
p Three.new.deep
module G3; def deep = [3, super]; end
p Three.new.deep

# a name every object answers: Kernel's text past both histories
module GoneT; end
module LaterT; end
class Txt; include GoneT; include LaterT; end
begin
  z = [(raise "x" if ARGV.empty?), (module GoneT; def to_s = "g"; end; 0)]
rescue
end
p Txt.new.to_s.start_with?("#<Txt")
module LaterT; def to_s = "l"; end
p Txt.new.to_s
