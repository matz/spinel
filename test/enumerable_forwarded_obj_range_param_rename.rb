# A forwarded block parameter named like a local of the inlined forwarding
# method must bind the caller's block parameter rather than the callee's
# renamed local when walking an object Range (emit_object_range_walk).

class Step
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = @n <=> other.n
  def succ = Step.new(@n + 1)
end

class RangeWrapTyped
  include Enumerable
  def initialize(r) = @range = r

  def each(&block)
    __enum_e = "callee_range_typed"
    __ev = "callee_ev"
    @range.each(&block)
    [__enum_e, __ev]
  end
end

class RangeWrapBoxed
  include Enumerable
  def initialize(r) = @range = r

  def each(&block)
    __enum_e = @range ? "callee_range_boxed" : 0
    __ev = @range ? :callee_ev : 0
    @range.each(&block)
    [__enum_e, __ev]
  end
end

rt = RangeWrapTyped.new(Step.new(1)..Step.new(3))
p rt.map { |x| x.n }
p rt.select { |x| x.n != 2 }.map(&:n)
p rt.first.n
p rt.first(2).map(&:n)
p rt.each { |x| x.n }

rb = RangeWrapBoxed.new(Step.new(4)..Step.new(6))
p rb.map { |x| x.n }
p rb.select { |x| x.n != 5 }.map(&:n)
p rb.first.n
p rb.first(2).map(&:n)
p rb.each { |x| x.n }
