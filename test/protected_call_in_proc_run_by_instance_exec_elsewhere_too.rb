# A protected method called on another receiver in a proc that both
# instance_exec and a plain call run: open where the self the run hands
# the proc is kind_of the method's owner, closed elsewhere, for an
# instance method and for a class method
class D; def v = 8; protected :v; end
class E < D; end
class F; end
d = D.new
q = proc { |x| d.v + x }
q << proc { 1 } if ARGV.size > 99
p d.instance_exec(1, &q), E.new.instance_exec(2, &q)
begin; F.new.instance_exec(3, &q); rescue NoMethodError => e; puts e.message; end
begin; 5.instance_exec(3, &q); rescue NoMethodError => e; puts e.message; end
begin; q.call(4); rescue NoMethodError => e; puts e.message; end
class C
  def self.saved = 7
  class << self
    protected :saved
  end
end
class C2 < C; end
class Z; end
pr = proc { C.saved + 1 }
pr << proc { 1 } if ARGV.size > 99
p C.instance_exec(&pr), C2.instance_exec(&pr)
begin; Z.instance_exec(&pr); rescue NoMethodError => e; puts e.message; end
begin; Z.new.instance_exec(&pr); rescue NoMethodError => e; puts e.message; end
begin; pr.call; rescue NoMethodError => e; puts e.message; end
