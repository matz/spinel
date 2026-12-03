class Helper
  def initialize(k, fn) = (@k = k; @fn = fn)
  def f(v)
    @fn.call
    v + @k
  end
end

h = nil
bump = -> { h = Helper.new(100, -> {}) }
h = Helper.new(10, bump)
p [1, 2].map(&h.method(:f))
p h.f(0)
