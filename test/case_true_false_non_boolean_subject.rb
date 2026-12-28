# `when true` and `when false` match only true and false: a subject held as a pointer (an Enumerator) was compared with
# 1 and 0, which cc warns about and -Werror refuses.
class K
  def to_s = "k"
end

def of(x)
  case x
  when nil then "nil"
  when true, false then "bool"
  else "other"
  end
end

def enum(x)
  case x
  when true then "true"
  when false then "false"
  when nil then "nil"
  else "enum"
  end
end

def list(x)
  case x
  when false, true then "bool"
  when Array then "list"
  else "none"
  end
end

def obj(x)
  case x
  when false then "false"
  when true then "true"
  when K then "K"
  else "none"
  end
end

def hash(x) = case x when true then 1 when false then 2 else 3 end
def str(x) = case x when true then 1 when false then 2 else 3 end
def num(x) = case x when true then 1 when false then 2 else 3 end
def flo(x) = case x when true then 1 when false then 2 else 3 end
def sym(x) = case x when true then 1 when false then 2 else 3 end
def bool(x) = case x when true then 1 when false then 2 else 3 end
def any(x) = case x when true then 1 when false then 2 else 3 end

none = ARGV.size > 0
p of([1].each), of([2].map)
p enum([1].each), enum(none ? [1].each : nil)
p list([1]), list(none ? [1] : nil)
p obj(K.new), obj(none ? K.new : nil)
p hash({ a: 1 }), hash(none ? { a: 1 } : nil)
p str("a"), str(none ? "a" : nil)
p num(1), num(0), num(none ? 1 : nil)
p flo(1.0), flo(0.0), flo(none ? 1.0 : nil)
p sym(:a), sym(none ? :a : nil)
p bool(true), bool(false), bool(none ? true : nil)
p any(true), any(false), any(nil), any(1), any("x"), any([])
