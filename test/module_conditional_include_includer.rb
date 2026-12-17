# A module whose body includes another module under a condition the run
# tells: its includers, and the includers of a module including it, have
# the inner module's methods where the include ran, and not where it did
# not; an alias the module makes of one is the inner module's method, and
# an includer's own def of the name answers before it.
module MN
  def m = :n_m
  def s = [:n_s]
end
module MF
  def m = :f_m
  def f = :f
end
module MM
  include MN if ARGV.size < 100
  alias k m
  def s = [:mm_s] + super
end
module MG
  include MN if ARGV.size < 100
  include MF if ARGV.size > 100
end
class Base
  def m = :base_m
  def s = [:base_s]
end
class A < Base
  include MM
end
class B < Base
  include MM
  def m = :b_m
end
module Outer
  include MM
end
class C
  include Outer
end
class G < Base
  include MG
end
p A.new.m, A.new.k, A.new.s, B.new.m, B.new.k, C.new.m, C.new.s, G.new.m
p((G.new.f rescue :none))
p A.include?(MN), G.include?(MF), A.ancestors.take(4), C.ancestors.take(4)
module MQ
  include MF if ARGV.size > 100
  def q = :q
end
class Q < Base
  include MQ
end
p Q.new.m, Q.new.q, Q.include?(MF)
module MO
  include MN if ARGV.size > 100
end
class D
  include MO
end
p((D.new.m rescue $!.message))
