# A type clone (make_type_clones) is keyed only by an argument that holds
# no nil, and decides nil's arms only for its own parameter: a value that
# may be nil at run time keeps the general method, and a local of the copy
# keeps its run-time test. Run with no arguments, so every
# `x = ... unless ARGV.empty?` below leaves x nil.
def kind(v)
  case v
  when Symbol then :sym
  when nil then :nil
  when Integer then :int
  when Float then :float
  else :other
  end
end

# a local assigned under a condition may still be nil when it is passed
i = 5 unless ARGV.empty?
f = 2.5 unless ARGV.empty?
s = :s unless ARGV.empty?
p kind(i), kind(f), kind(s), kind(1), kind(1.5), kind(:a)

# one assigned on every path before the call is no nil
j = 4
t = :t
p kind(j), kind(t)
def local_kind
  z = 7
  kind(z)
end
p local_kind

# a local of the copy written nil, then a value on one path only
def later(x)
  y = nil
  y = 1 unless ARGV.empty?
  if x.is_a?(Integer)
    y.is_a?(Integer) ? :integer : :nil
  else
    :other
  end
end
p later(1), later(:s)

# false is no nil: the copy for a Boolean keeps `when false`
def flag(v)
  case v
  when Integer then 1
  when nil then 4
  when false then 6
  else 7
  end
end
p flag(1), flag(nil), flag(false), flag(true)

# `when nil` against a Symbol or a Range that cannot be nil
def sym_or_nil(v)
  case v
  when nil then :n
  else :x
  end
end
def range_or_nil(v)
  case v
  when nil then :n
  else :x
  end
end
p sym_or_nil(:a), range_or_nil(1..2)
