# A module's def that may not have run, of a name every object answers:
# where the def has not run the call meets Object's own method, whose
# answer has the builtin's type (dup, clone, itself and freeze answer the
# receiver), with the module's def's visibility where it ran.

module D; end
class Host; include D; def initialize; @a = 1; end; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module D; def dup = :d; def clone = :d; def itself = :d; def freeze = :d; end; 0)]
rescue
end
h = Host.new
p h.dup.class, h.clone.class, h.itself.class, h.freeze.class

module E; end
class HostE; include E; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module E; def methods = :e; def respond_to?(n) = :e; end; 0)]
rescue
end
p HostE.new.methods.class, HostE.new.respond_to?(:zzz)

module F; end
class HostF; include F; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module F; protected def frozen? = :f; private def dup = :f; end; 0)]
rescue
end
p HostF.new.frozen?, HostF.new.dup.class
class HostF; def frozen? = :h; def dup = :h; end
p HostF.new.frozen?, HostF.new.dup

# a value that may hold another class's object, and a Hash key, hash it as
# the call does: Object's where the module's def has not run
module G; end
class HostG; include G; end
class OtherG; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module G; def hash = 7; end; 0)]
rescue
end
g = HostG.new
x = g.hash
v = [g, OtherG.new][ARGV.size % 1]
p x == v.hash, x == 7, v.hash == 9, {g => 1}[g]
class HostG; def hash = 9; end
p g.hash, v.hash
# a Hash key of a subclass's instance beside one of the class, whose
# hash only the runtime's hook runs
module DH; end
class HostH; include DH; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module DH; def hash = 7; end; 0)]
rescue
end
hh = HostH.new
class SubH < HostH; end
sh = SubH.new
xs = sh.hash
kh = {sh => 1, hh => 2}
p kh[sh], kh[hh], xs == sh.hash, [sh, sh].uniq.size
class HostH; def hash = 9; end
p kh[sh], sh.hash, {sh => 3}[sh]
