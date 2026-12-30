# A forwarded block parameter named like a local of the inlined forwarding
# method must bind the caller's block parameter rather than the callee's
# renamed local, for single parameters, rest parameters (|*__ev|), and
# Enumerable methods.

class Cb
  attr_reader :kind
  def initialize(kind) = @kind = kind
end

class ChainEnum
  include Enumerable
  attr_reader :items
  def initialize = @items = []
  def copy_from(other) = @items = other.items

  def each(&block)
    __enum_e = "callee_enum_e"
    __ev = "callee_ev"
    @items.each(&block)
    [__enum_e, __ev]
  end

  def each_idx(&block)
    i = "callee_i"
    @items.each_with_index(&block)
    i
  end
end

def run_forwarded_ewi(w)
  out = []
  res = w.each_idx do |x, i|
    i = "s" if i == 1
    out << [x.kind, i]
    yield(i)
  end
  [out, res]
end

class ChainSameType
  include Enumerable
  attr_reader :items
  def initialize = @items = []
  def copy_from(other) = @items = other.items

  def each(&block)
    __enum_e = :keep_me
    __ev = [:keep_rest]
    @items.each(&block)
    [__enum_e, __ev]
  end
end

c = ChainEnum.new
c.items << Cb.new(:a) << Cb.new(:b) << Cb.new(:c)
p c.map { |x| x.kind }
p c.select { |x| x.kind != :b }.map(&:kind)
p c.find { |x| x.kind == :b }&.kind
p c.first.kind
p c.first(2).map(&:kind)
p c.each_with_index.map { |x, i| [x.kind, i] }
p c.each { |x| x.kind }

s = ChainSameType.new
s.items << Cb.new(:x) << Cb.new(:y)
p s.map { |x| x.kind }
p s.first.kind
p s.each { |x| x.kind }

seen = []
p run_forwarded_ewi(c) { |v| seen << v }
p seen
