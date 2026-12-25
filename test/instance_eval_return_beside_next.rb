# an instance_eval block at a method's end that returns from the method, but
# has a `next` of its own too: the call answers the next's value there
class K
  def get = 5
end
def one(o, flag)
  o.instance_eval do
    next get if flag
    return get + 1
  end
end
p one(K.new, true), one(K.new, false)
def bare(o, flag)
  o.instance_eval do
    next if flag
    return get
  end
end
p bare(K.new, true), bare(K.new, false)
def ex(o, flag)
  o.instance_exec(3) do |x|
    next x if flag
    return x + get
  end
end
p ex(K.new, true), ex(K.new, false)
def ce(k, flag) = k.class_eval { next name if flag; return "r" }
p ce(K, true), ce(K, false)
def id(x) = x
def handed(o, flag)
  id(o.instance_eval { next get if flag; return 0 })
end
p handed(K.new, true), handed(K.new, false)
# a next of a block inside it is that block's own
def nest(o, flag)
  o.instance_eval do
    [1, 2].each { |v| next if v == 1; p v }
    return get if flag
    return 2
  end
end
p nest(K.new, true), nest(K.new, false)
def two(o, flag)
  o.instance_eval do
    next 7 if flag
    return 42
  end
end
p two(1, true), two("a", true), two("a", false)
