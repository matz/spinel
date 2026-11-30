# A module's def that may not have run, ahead of the includer's own later
# def: a call before that def meets Kernel's inspect or to_s where the
# module's def has not run, whatever the versions' visibility, the call's
# count or its block, and so does a Method made there.

module A; end
class HostA; include A; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module A; def inspect = 1; end; 0)]
rescue
end
p HostA.new.inspect.start_with?("#<HostA")
class HostA; private def inspect = 2; def via = inspect; end
p((HostA.new.inspect rescue $!.class), HostA.new.via)

module B; end
class HostB; include B; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module B; def inspect(a = 5) = a; end; 0)]
rescue
end
p HostB.new.inspect.start_with?("#<HostB"), (HostB.new.inspect(7) rescue $!.message)
p HostB.new.inspect { 1 }.start_with?("#<HostB")
class HostB; def inspect(a = 6) = [a, block_given?]; end
p HostB.new.inspect, HostB.new.inspect(8) { }

module C; end
class HostC; include C; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module C; def to_s = "c"; end; 0)]
rescue
end
m = HostC.new.method(:to_s)
p m.owner, m.arity, m.source_location, m.call.start_with?("#<HostC")
p m.inspect
class HostC; def to_s = "h"; end
p HostC.new.method(:to_s).owner, HostC.new.to_s, m.owner

module D; end
class HostD; include D; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module D; def hash = 7; def frozen? = :d; end; 0)]
rescue
end
p HostD.new.hash.is_a?(Integer), HostD.new.hash == 7, HostD.new.frozen?
class HostD; private def hash = 9; def frozen? = :h; def via = hash; end
p((HostD.new.hash rescue $!.class), HostD.new.via, HostD.new.frozen?)

module E; end
class HostE; include E; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module E; def inspect(*a) = "e#{a.size}"; end; 0)]
rescue
end
p HostE.new.inspect(*[]).start_with?("#<HostE"), (HostE.new.inspect(*[1]) rescue $!.message)
me = HostE.new.method(:inspect)
p me.owner, me.arity
class HostE; def inspect(*a) = "h#{a.size}"; end
p HostE.new.inspect, HostE.new.inspect(1), me.owner
