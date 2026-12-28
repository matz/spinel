# `include M` where M includes N, in a class whose superclass has N under a
# condition: N comes once, from the superclass where it has N by then.
module N
  def go = [:N] + super
  def lone = [:N]
end
module M
  include N
  def own = [:M]
end
module Deep
  include M
end
class Base
  def go = [:base]
end
YES = ARGV.empty?
NO = ARGV.size > 5

class P1 < Base; include N if YES; def go = [:P1] + super; end
class C1 < P1; include M; end
p C1.new.go, C1.new.lone, C1.new.own, C1.ancestors.first(4)
class P2 < Base; include N if NO; def go = [:P2] + super; end
class C2 < P2; include M; end
p C2.new.go, C2.new.lone, C2.new.own, C2.ancestors.first(4)

# a method of the module's own in front, and a module further out
module Over
  include N
  def go = [:Over] + super
end
class C3 < P1; include Over; def go = [:C3] + super; end
class C4 < P2; include Over; def go = [:C4] + super; end
p C3.new.go, C4.new.go
class C5 < P1; include Deep; end
class C6 < P2; include Deep; end
p C5.new.go, C5.ancestors.first(5), C6.new.go, C6.ancestors.first(5)

# through a class between, a class below that takes another such module, and N by its own word
class Q7 < P1; end
class C7 < Q7; include M; end
class D7 < C7; include Over; end
p C7.new.go, D7.new.go
class C8 < P2; include M; end
class D8 < C8; include Over; end
p C8.new.go, D8.new.go
class C9 < P2; include N; include M; end
p C9.new.go, C9.ancestors.first(4)

# a module that holds a constant
module Holds
  LIMIT = 3
  include N
end
class C10 < P1; include Holds; end
p C10.new.go, C10::LIMIT

# asked of the class
p C1.include?(N), C2.include?(N), C2.new.is_a?(N), C1.instance_method(:own).owner

# a def that asks for its super keeps its answer where the superclass has no N
module Asks
  def ask = [:Asks] + (defined?(super) ? super : [])
end
module Brings
  include Asks
end
class P13 < Base; include Asks if NO; end
class C13 < P13; include Brings; end
p C13.new.ask
