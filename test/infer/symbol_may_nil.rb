class SymBox
  def initialize(flag)
    @s = :a if flag
    @t = :b
  end

  def reads
    a = @s
    b = @t
    [a, b]
  end
end

def sym_maybe_nil(flag)
  if flag
    s = :a
  end
  x = s.itself
  [s, x]
end

def sym_maybe_nil_calls(flag)
  if flag
    s = :a
  end
  y = s.to_sym
  _len = s.length
  z = s
  [y, z]
end

def sym_never_nil
  s = :a
  x = s.itself
  y = s.to_sym
  [s, x, y]
end

p SymBox.new(true).reads, SymBox.new(false).reads, sym_maybe_nil(true), sym_maybe_nil(false), sym_maybe_nil_calls(true), sym_never_nil
