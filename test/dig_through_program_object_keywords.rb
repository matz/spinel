# A dig walk that lands part way on a program object whose #dig takes
# keywords calls it with the keys left as positional arguments: the keywords
# take their defaults (a Hash key stays positional), a **rest is empty, and
# a required keyword is CRuby's ArgumentError.

class K1
  def dig(a, b = :d, mode: :m) = [a, b, mode]
end
class K2
  def dig(a, *rest, flag: false, **opts) = [a, rest, flag, opts]
end
class K3
  def dig(a, need:) = [a, need]
end
class K4
  def dig(*keys, scale: 10) = keys.map { |k| k * scale }
end

h = {k1: K1.new, k2: K2.new, k3: K3.new, k4: K4.new}
p h.dig(:k1, 1)
p h.dig(:k1, 1, 2)
p h.dig(:k2, 1)
p h.dig(:k2, 1, 2, 3)
p h.dig(:k2, 1, {flag: true})
p h.dig(:k1, 1, {mode: :z})
p h.dig(:k4, 1, 2)
p [[K4.new]].dig(0, 0, 3)
begin
  h.dig(:k3, 1)
rescue ArgumentError => e
  p e.message
end
begin
  h.dig(:k1, 1, 2, 3)
rescue ArgumentError => e
  p e.message
end

# direct calls with keywords
p K1.new.dig(5, mode: :direct)
p K2.new.dig(6, 7, flag: true, extra: 1)
p K3.new.dig(8, need: :given)
p K4.new.dig(2, scale: 3)
