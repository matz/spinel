# A yielding method called without a block answers another value, which
# --emit-rbs writes beside the value with a block: `-> (T | U)`. Two kinds
# RBS spells alike (an Enumerator and a boxed value are both `untyped`)
# were written twice, `-> (untyped | untyped)`.
class Runner
  def initialize(n) = @n = n
  def run
    return (@n > 0 ? 1 : "a") unless block_given?
    yield 1
    [1, 2].each
  end
end
p Runner.new(1).run
p Runner.new(0).run
Runner.new(1).run { |x| p x }
