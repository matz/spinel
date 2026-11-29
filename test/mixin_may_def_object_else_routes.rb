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
