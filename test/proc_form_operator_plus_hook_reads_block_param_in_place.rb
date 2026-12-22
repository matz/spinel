# A yielding + whose &b only a block run in place reads: Array#sum and
# inject(:+) run it through the runtime operator hook, which calls its proc form
class M
  attr_reader :v
  def initialize(v) = @v = v
  def +(o, &b)
    yield if b
    [1].each { b&.call(1) }
    M.new(v + o.v)
  end
end
p [M.new(1), M.new(2)].sum(M.new(0)).v
p [M.new(3), M.new(4)].inject(:+).v
