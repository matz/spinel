# A class's def that calls super beside a module that got its method
# from an include a later body of the module ran: the super reaches the
# module's method, and the class's def answers first.

module Dep
  def from_dep = :dep
  def other = :other_dep
end
module M; end
x = 1
module M; include Dep; end

class C1
  include M
  def from_dep = [:c1_own, super]
end

class C2
  def from_dep = [:c2_own, super]
  include M
end

class C3
  include M
  def from_dep = [:c3_own, super]
  alias_method :aliased, :from_dep
  alias_method :dep_alias, :other
end

module Pre
  def from_dep = [:pre, super]
end

class C4
  include M
  prepend Pre
  def from_dep = [:c4_own, super]
end

class C5
  include M
  def other = [:c5_own, super]
end

p C1.new.from_dep
p C3.new.from_dep, C3.new.aliased, C3.new.dep_alias
p C4.new.from_dep, C5.new.other, C5.new.from_dep
p x
begin
  C2.new.from_dep
  p :c2_ok
rescue NoMethodError => e
  p :c2_err
end
