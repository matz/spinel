# super in a class's initialize_dup or initialize_clone runs the method of the
# name a module it includes has, and the module's super goes on to the
# initialize_copy of the class.
module M1
  attr_reader :a
  def initialize_copy(o)
    super
    (@a ||= []) << "M1c"
  end
  def initialize_clone(o, freeze: nil)
    super
    @a << "M1"
  end
end
module M2
  def initialize_clone(o, freeze: nil)
    super
    @a << "M2"
  end
end
class R
  include M1
  include M2
  def initialize_clone(o, freeze: nil)
    super
    @a << "R"
  end
end
class Q < R; end
class V
  include M1
end
p R.new.clone.a, R.new.dup.a, Q.new.clone.a, V.new.clone.a, V.new.dup.a
p [R.new, 1][0].clone.a, [Q.new, 1][0].dup.a
module P1
  def initialize_dup(o)
    super
    @a << "P1"
  end
end
class W
  prepend P1
  include M1
  def initialize_dup(o)
    super
    @a << "W"
  end
end
p W.new.dup.a, W.new.clone.a
module Mk5
  attr_reader :m
  def initialize_dup(o)
    @m = "mk"
    super
  end
  def go(o) = @m = "go"
end
class R5
  include Mk5
  attr_reader :c
  def initialize_dup(o)
    super
  end
  def initialize_copy(o)
    @c = "copy"
  end
  def go(o)
    super
  end
end
r = R5.new.dup
p r.m, r.c
r.go(1)
p r.m
class A5
  attr_reader :l
  def initialize_dup(o)
    super
    (@l ||= []) << "A"
  end
end
class B5 < A5
  prepend(Module.new { def x = 1 })
  include Mk5
  def initialize_dup(o)
    super
    @l << "B"
  end
end
b = B5.new.dup
p b.m, b.l
module M7
  attr_reader :s
  def initialize_copy(o)
    @s = defined?(super)
  end
  def initialize_dup(o)
    super if defined?(super)
    @s = [@s, defined?(super)]
  end
end
class A7; include M7; end
class B7; include M7; def initialize_dup(o) = super; end
p A7.new.dup.s, B7.new.dup.s
