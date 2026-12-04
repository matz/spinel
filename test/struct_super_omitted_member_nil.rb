# spinel: int64
# A member a Struct's `super` leaves out is nil, as Struct's initialize
# leaves it: past the positional arguments, or a keyword no key names (a
# Data's raises).

class T < Struct.new(:a, :b); def initialize(a) = a > 0 ? super(a, 2) : super(a); end
p T.new(1).to_a, T.new(0).to_a, T.new(0).b.nil?
p((T.new(0).b + 1 rescue $!.class))

class F < Struct.new(:a, :f); def initialize(a) = a > 0 ? super(a, 1.5) : super(a); end
p F.new(1).f, F.new(0).f, (F.new(0).f || 2.5)

S = Struct.new(:a, :b, keyword_init: true)
class S; def initialize(a:, b: 0) = b > 0 ? super(a: a, b: b) : super(a: a); end
p S.new(a: 1, b: 2).to_a, S.new(a: 1).to_a, S.new(a: 1).b.nil?

D = Data.define(:a, :b)
class D; def initialize(a:, b: 0) = b > 0 ? super(a: a, b: b) : super(a: a); end
p((D.new(a: 1, b: 2).to_h rescue $!.class))
p((D.new(a: 1).to_h rescue $!.class))

class W < Struct.new(:a, :b); end
w0 = W.new(4)
p w0.b, (w0.b || 7)
class W; def initialize(a, b = 2**41) = super(a, b); end
p w0.b, W.new(2**40).to_a

class R < Struct.new(:a, :b)
  def initialize(a, mode)
    if mode == 0
      self.b = "seed"
      super(a)
    elsif mode == 1
      super(a, "seed")
      super(a + 1)
    else
      super(a, "kept")
    end
  end
end
p R.new(1, 0).to_a, R.new(1, 1).to_a, R.new(1, 2).to_a
