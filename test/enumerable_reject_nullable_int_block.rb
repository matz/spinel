# Enumerable#reject rewritten onto __enum_s_reject must invalidate the yield
# call-site index so a nullable Integer block is typed as nullable rather than
# raising TypeError on nil.
class Pair
  include Enumerable
  def each
    yield 1
    yield 2
  end
end

n = 0
p Pair.new.reject { |x| n += x if x > 5 }, n
