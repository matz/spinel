# An ivar the program asks defined? of, written as the last statement of a
# block that a yield runs for its value: class-level and instance ivars,
# =, ||= and +=, nested blocks, and a nil value.
def on_main
  yield
end
def twice
  [yield, yield]
end
class Type
  def self.a?
    return @a if defined?(@a)
    on_main { @a = true }
  end
  def self.b
    return @b if defined?(@b)
    on_main { @b ||= "s" }
  end
  def self.c
    @c = 1 unless defined?(@c)
    twice { @c += 1 }
  end
  def self.d
    v = on_main { @d = [1, 2] }
    [v, defined?(@d)]
  end
end
class Inst
  def e
    return @e if defined?(@e)
    on_main { @e = :sym }
  end
  def f
    x = on_main { @f = nil }
    [x, defined?(@f)]
  end
  def g
    on_main { on_main { @g = 2.5 } }
  end
  def h = defined?(@g)
end
p Type.a?, Type.a?, Type.b, Type.b, Type.c, Type.d
i = Inst.new
p i.e, i.e, i.f, i.g, i.h
p [1, 2].map { |n| Type.c }
