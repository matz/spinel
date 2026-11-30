# A class or module body in a value runs whole once it opens, as a top-level body does: in a begin with a rescue
# clause or an iterator's block its forms apply where the body surely opens, a form after a statement of the body
# that may raise, or behind a part of the statement that may, may not have run, and in a loop a form runs again with
# its statement.
def boom = raise("boom")

# an include in a rescued begin, with no raise, after a raise in the body, and after the body
module BegM; def source = 1; end
class BegK; end
begin
  z = [(class BegK; include BegM; end; 0)]
rescue => e
  p e.message
end
p BegK.new.source
class BegRaiseK; end
begin
  z = [(class BegRaiseK; include BegM; def q = 2; raise "in body"; end; 0)]
rescue => e
  p e.message
end
p [BegRaiseK.new.q, BegRaiseK.new.source]
class BegAfterK; end
begin
  z = [(class BegAfterK; include BegM; end; raise("after body"))]
rescue => e
  p e.message
end
p BegAfterK.new.source

# ...in an iterator's block that runs it, twice, and no time
class EachK; end
n = 0
[1, 2].each { z = [(class EachK; include BegM; end; n += 1)] }
p [EachK.new.source, n]
class NoneK; def m = 0; end
[].each { z = [(class NoneK; def m = 1; include BegM; end; 0)] }
p [NoneK.new.m, (NoneK.new.source rescue $!.class)]

# ...a prepend, an extend, a module_function and an attr_accessor there
module BegP; def m = [:pre, super]; end
module BegE; def em = :em; end
class FormsK; def m = :k; end
module FormsU; end
begin
  z = [(class FormsK; prepend BegP; extend BegE; attr_accessor :v; end; (module FormsU; module_function; def h = 3; end; 0))]
rescue
end
f = FormsK.new
f.v = 5
p [f.m, FormsK.em, f.v, FormsU.h]

# a part of the statement ahead of the body that may raise: the body may not open
class AheadK; def m = 0; end
begin
  z = [boom, (class AheadK; def m = 1; include BegM; end; 0)]
rescue
end
p [AheadK.new.m, (AheadK.new.source rescue $!.class)]
class AheadLoneK; end
begin
  z = [boom, (class AheadLoneK; def m = 1; end; 0)]
rescue
end
p((AheadLoneK.new.m rescue $!.class))
class AheadRunK; end
begin
  z = [(AheadRunK.new.source rescue :none), (class AheadRunK; include BegM; end; 0), AheadRunK.new.source]
  p z
rescue
end
p AheadRunK.new.source
class AheadQuietK; end
begin
  z = [1, nil, (class AheadQuietK; include BegM; end; 0)]
rescue
end
p AheadQuietK.new.source

# ...and a statement of the body that may raise ahead of a form
class InBodyK; def m = 0; end
begin
  z = [(class InBodyK; boom; def m = 1; include BegM; end; 0)]
rescue
end
p [InBodyK.new.m, (InBodyK.new.source rescue $!.class)]
class InBodyLoneK; end
begin
  z = [(class InBodyLoneK; begin; raise "x"; ensure; end; def m = 1; end; 0)]
rescue
end
p((InBodyLoneK.new.m rescue $!.class))

# a begin a rescue retries
class RetryK; end
t = 0
begin
  z = [(class RetryK; include BegM; end; t += 1)]
  raise "again" if t < 2
rescue
  retry
end
p [RetryK.new.source, t]

# in a loop, a form runs again with its statement
class LoopK; def m = 0; end
i = 0
while i < 2
  z = [LoopK.new.m, (class LoopK; def m = 1 + 1; end; 0), LoopK.new.m]
  p z
  i += 1
end
class UntilK; def m = 0; end
i = 0
begin
  z = [UntilK.new.m, (class UntilK; def m = 5; end; 0)]
  p z
  i += 1
end until i >= 2
