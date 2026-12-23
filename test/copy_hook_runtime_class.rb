# dup and clone run the copy hooks of the object's own class.
class Star
  attr_reader :w
  def initialize_copy(*)
    super
    @w = :ran
  end
end
p Star.new.dup.w, Star.new.clone.w

class Splat
  attr_reader :w
  def initialize_copy(*originals)
    super(*originals)
    @w = originals.size
  end
end
p Splat.new.dup.w

# A dup in an inherited method runs the subclass's hook.
class Parent
  attr_reader :w
  def copy = dup
  def cl = clone
  def initialize_copy(original)
    super
    @w = :parent
  end
end
class Child < Parent
  def initialize_copy(original)
    super
    @w = :child
  end
end
class Grandchild < Child; end
class Sibling < Parent
  def initialize_dup(original)
    super
    @w = [:sibling, @w]
  end
end
p [Parent, Child, Grandchild, Sibling].map { |k| k.new.copy.w }
p Child.new.cl.w, Grandchild.new.cl.class, Sibling.new.cl.w

# The class has no initialize_copy of its own above the subclass's.
class Plain
  def copy = dup
end
class Hooked < Plain
  attr_reader :w
  def initialize_copy(original)
    super
    @w = :hooked
  end
end
p Hooked.new.copy.w, Plain.new.copy.class

# A parent's initialize_dup, whose super reaches the child's initialize_copy.
class Dupper
  attr_reader :w, :d
  def initialize_dup(original)
    @d = :dup
    super
  end
end
class Copier < Dupper
  def initialize_copy(original)
    super
    @w = :copy
  end
end
x = Copier.new.dup
p x.w, x.d
p Dupper.new.dup.d

# Copying other boxed values is as it was.
def copy(value) = value.dup
p copy("s"), copy([1]), copy(1), copy(nil)

# An exception subclass's copy runs its hook too.
class Failed < StandardError
  attr_reader :q
  def initialize_copy(original)
    super
    @q = [3, original.message]
  end
end
class Sharper < Failed
  def initialize_copy(original)
    super
    @q = :sharper
  end
end
class Quiet < StandardError; end
e = Failed.new("m")
p e.dup.q, e.clone.q, e.dup.message, Sharper.new.dup.q
e.freeze
p e.clone.frozen?, e.dup.frozen?, e.clone.q
begin; raise Failed, "r"; rescue Failed => r; p r.dup.q; end
p Quiet.new("quiet").dup.message
boxed = [Failed.new("boxed"), 1][0]
p boxed.dup.q

# The original a subclass's copy hands an inherited hook is the subclass's.
class Base
  attr_reader :n, :seen
  def initialize = @n = 5
  def me = dup
  def initialize_copy(*originals)
    super
    original = originals[0]
    @seen = [original.n, original.class, original.is_a?(Derived), original.tag]
  end
  def tag = :base
end
class Derived < Base
  def tag = :derived
end
p Derived.new.me.seen, Derived.new.dup.seen
p Base.new.me.seen

class Taker
  attr_reader :seen
  def me = clone
  def initialize_copy(original)
    super
    @seen = [original.class, original.tag]
  end
  def tag = :taker
end
class Heir < Taker
  def tag = :heir
end
p Heir.new.me.seen, Taker.new.me.seen

# A subclass's exception held as the parent's is copied without the hook.
class Root < StandardError
  attr_reader :n
  def initialize(message = "x")
    super
    @n = 5
  end
  def me = dup
  def initialize_copy(original)
    super
    @m = original.tag
  end
  def tag = :root
  attr_reader :m
end
class Leaf < Root
  def tag = :leaf
end
def held(error) = error.dup
p Leaf.new.me.n, held(Leaf.new).n, Leaf.new.me.class
p Root.new.dup.m, Root.new.me.m, Leaf.new.dup.m
