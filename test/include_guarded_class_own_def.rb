# A class's own method answers before a method its module got from an
# include a later body of the module ran (the copy stands behind the
# class's def), whether the class includes the module before or after
# defining it.

module Dep
  def from_dep = :dep
  def other = :other_dep
end
module M; end
x = 1
module M; include Dep; end

class C1
  include M
  def from_dep = :c1_own
end

class C2
  def from_dep = :c2_own
  include M
end

class C4
  include M
end

p C1.new.from_dep, C2.new.from_dep, C4.new.from_dep
p C1.new.other, x

module Dep2
  def self.store(&b) = b
  @b = store { def from_blk = :blk }
end
module M2; end
module M2; include Dep2; end
class C5
  include M2
  def from_blk = :c5_own
end
p C5.new.from_blk

class C9
  include M
  def from_dep = :c9
end
class C9; remove_method :from_dep; end
class C10
  include M
  def from_dep = :c10
  remove_method :from_dep
end
class C11
  include M
  def from_dep = :c11
  undef_method :from_dep
end
p C9.new.from_dep, C10.new.from_dep
begin
  C11.new.from_dep
rescue NoMethodError
  p :undef
end

class C6
  include M
  def from_dep = :c6_own
  alias_method :aliased, :from_dep
end
p C6.new.from_dep, C6.new.aliased
