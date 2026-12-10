# Dynamic blockless Class-value `k.new(x)` routed through emit_class_value_new_kw
# because another class has a yielding versioned initialize must still construct
# Struct and Data classes (including nil-fill and excess-arg ArgumentError).
S = Struct.new(:v)
S2 = Struct.new(:a, :b)
D = Data.define(:v)
SK = Struct.new(:v, keyword_init: true)

class C
  attr_reader :v
  def initialize(x)
    yield x if block_given?
    @v = x
  end
end

mk1 = ->(k) { k.new(2) }
mk2 = ->(k) { k.new(1, 2) }

p [:s_before, mk1.call(S).v]
p [:s2_before, mk1.call(S2).to_a]
p [:d_before, mk1.call(D).v]
p [:c_before, mk1.call(C).v]

begin
  mk2.call(S)
  p [:s_over_ok]
rescue ArgumentError => e
  p [:s_over, e.class]
end

begin
  mk1.call(SK)
  p [:sk_pos_ok]
rescue ArgumentError => e
  p [:sk_pos, e.class]
end

class C
  def initialize(x)
    yield x if block_given?
    @v = x + 10
  end
end

p [:s_after, mk1.call(S).v]
p [:d_after, mk1.call(D).v]
p [:c_after, mk1.call(C).v]
