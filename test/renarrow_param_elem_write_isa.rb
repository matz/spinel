# An Array stored through an Array parameter into what read as an
# Array[Integer]: the store is held until the re-narrow, and until then
# `x = buf[1]` reads an Integer. The class tests on `x` wait for the
# settled types instead of folding on that Integer, which dropped the
# Array arm for good (`:not` for both calls).
def pick(k) = k.odd? ? [1, 2] : 3

module Tool
  def self.put(a, k)
    a[1] = pick(k)
    0
  end
end

def work(k)
  buf = Array.new(3, 7)
  Tool.put(buf, k)
  x = buf[1]
  y = buf.fetch(1)
  r = [x.is_a?(Array) ? :arr : :not]
  r << (y.kind_of?(Array) ? :kind : :nokind)
  r << :unless_not unless x.is_a?(Array)
  r << case y
       when Array then :when_arr
       else :when_else
       end
  r
end

p work(1)
p work(2)
