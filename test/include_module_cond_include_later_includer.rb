# A module that includes another under a condition, included by a class later:
# the other module's methods answer on the class only once both includes ran
module Dep2
  def n = :dep2
  def k = :k
end
module M2
  include Dep2 if ARGV.empty?
  def own = :own
end
class D; end
class E; include M2; end
def try(o, m)
  o.send(m)
rescue NoMethodError
  :none
end
p try(D.new, :n), try(E.new, :n), try(E.new, :own), try(E.new, :k)
class D; include M2; end
p try(D.new, :n), try(D.new, :own), try(D.new, :k)
class F
  include M2 if ARGV.size < 2
end
p try(F.new, :n), try(F.new, :own)
module Late; end
class G; include Late; end
module Late
  include Dep2 if ARGV.empty?
end
p try(G.new, :n)
