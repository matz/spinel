# A value that stays boxed, stored through an Array parameter at the end of
# a chain of calls. The store is held until the re-narrow, which resets the
# chain's boxed parameters and can end before the value has come down the
# chain again, so the store decided only after it. The fixpoint now runs
# once more after a re-narrow that held a store, and the store decides in
# its rounds. Decided after the rounds, `x.fdiv(2)` stayed on the Integer
# builtin's copy under --int-overflow=promote (7.5.fdiv(2) printed 3.5,
# 7.5.gcd(3) 1.5), and the guard in the `sum` block no longer narrowed `e`
# to Float.
module Tool
  def self.put(a, v)
    a[1] = v
    0
  end
end

class W
  def run4(a, v) = Tool.put(a, v)
  def run3(a, v) = run4(a, v)
  def run2(a, v) = run3(a, v)
  def run1(a, v) = run2(a, v)
  def pick(i) = i.odd? ? 15 : 7.5

  def work(n)
    buf = Array.new(2, 7)
    run1(buf, pick(n))
    x = buf.fetch(1)
    r = [x.fdiv(2), buf.map { |e| e.fdiv(2) }]
    begin
      r << x.gcd(3)
    rescue NoMethodError => e
      r << e.class
    end
    r << buf.sum { |e| e.is_a?(Float) ? e : 0.0 }
    r
  end
end

w = W.new
p w.work(1)
p w.work(2)
