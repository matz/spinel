# A call on `(f; @c)`, statements in parentheses ending in an ivar read
# that is still nil, raises NoMethodError as a call on `@c` does; the
# statements before it run once, ahead of the test.

class C
  def initialize
    @runs = 0
  end
  attr_reader :runs

  def c = (@c ||= {})
  def tick = (@runs += 1)

  def put_s(k, v)
    (tick; @c)[k] = v
  end

  def put_v(k, v)
    x = ((tick; @c)[k] = v)
    x
  end

  def get(k)
    (tick; @c)[k]
  end

  def size_of
    (tick; @c).size
  end

  def fill_then_put(k, v)
    (c; @c)[k] = v
    @c
  end
end

o = C.new
[-> { o.put_s("x", "y") }, -> { o.put_v("x", "y") }, -> { o.get("x") }, -> { o.size_of }].each do |f|
  begin
    f.call
  rescue NoMethodError => e
    p e.class
  end
end
p o.runs
p o.fill_then_put("a", "b")
o.c
o.put_s("k", "v")
p o.get("k"), o.size_of, o.runs
