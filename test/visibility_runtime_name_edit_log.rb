# A class method that sets a method's visibility by a name the run gives
# (`private(name)`, `public(name)`, `protected(name)`, or a send of a
# visibility the run picks) closes the method to a call from outside: the
# call raises NoMethodError in CRuby's words, a call from inside still runs
# it, a protected method answers a caller of its class, a subclass's own
# definition keeps its visibility, the edit on a subclass leaves its
# superclass's alone, and reflection reads the visibility the run gave.
class Base
  def self.hide(name) = private(name)
  def self.show(name) = public(name)
  def self.guard(name) = protected(name)
  def self.vis_for(k) = k == 1 ? :private : :public
  def self.apply(k, name)
    vis = vis_for(k)
    send(vis, name)
  end
  def alpha = "alpha"
  def beta = "beta"
  def gamma = "gamma"
  def peer(o) = o.gamma
  def call_own = alpha
end
class Kid < Base
  def beta = "kid beta"
end
class Other
  def poke(o) = o.gamma
end

def attempt
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
names = [:alpha, "beta", :gamma, "missing"]
b = Base.new
k = Kid.new
n0 = names[0]
attempt { [b.alpha, k.alpha] }
Base.hide(names[0])
attempt { b.alpha }
attempt { k.alpha }
attempt { b.call_own }
attempt { [b.respond_to?(n0), k.respond_to?(n0)] }
attempt { [Base.private_method_defined?(:alpha), Base.public_method_defined?(:alpha), Kid.private_method_defined?(:alpha)] }
Base.hide(names[1])
attempt { b.beta }
attempt { k.beta }
Base.guard(names[2])
attempt { b.gamma }
attempt { b.peer(k) }
attempt { Other.new.poke(b) }
attempt { [Base.protected_method_defined?(:gamma), Base.method_defined?(:gamma)] }
Base.show(names[0])
attempt { b.alpha }
Kid.apply(1, names[0])
attempt { b.alpha }
attempt { k.alpha }
Kid.apply(2, names[0])
attempt { k.alpha }
begin
  Base.hide(names[3])
rescue NameError => e
  puts e.message
end
