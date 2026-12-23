# A module's private or protected method that a class gets by an include
# that may not run, or that runs after a call, keeps its visibility: a call
# with a receiver raises NoMethodError once the include has run, and
# reaches what was there before it until then.

module P
  private def v = :p
  def w = v
end

class D
  if ARGV.empty? then include P end
  def via = w
end
begin; p D.new.v; rescue NoMethodError => e; p e.message; end
p D.new.via, D.new.send(:v)

class B
  def v = :b
end
class D2 < B
  if ARGV.empty? then include P end
end
begin; p D2.new.v; rescue NoMethodError => e; p e.message; end

class D3 < B
end
begin; p D3.new.v; rescue NoMethodError => e; p e.message; end
class D3
  include P
end
begin; p D3.new.v; rescue NoMethodError => e; p e.message; end

class E
  def v = :e
end
begin; p E.new.v; rescue NoMethodError => e; p e.message; end
class E
  prepend P
end
begin; p E.new.v; rescue NoMethodError => e; p e.message; end

module Q
  protected def q = :q
  def cmp(o) = o.q
end
class F
  if ARGV.empty? then include Q end
end
begin; p F.new.q; rescue NoMethodError => e; p e.message; end
p F.new.cmp(F.new)
