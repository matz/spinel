# A Symbol made at run time of a String the program spells, and a name only an `alias` spells, are names a send takes.
class Money
  def initialize(n) = @n = n
  def label = "EUR #{@n}"
  def hidden = "hidden #{@n}"
  def twice = @n * 2
end

def conv(opts)
  f = opts[:f]
  f ? f.to_proc : nil
end

m = Money.new(3)
p conv({ g: :twice })
puts conv({ f: "hidden" }.transform_values(&:to_sym)).call(m)
puts conv({ "f" => "label" }.transform_keys(&:to_sym).transform_values(&:to_sym)).call(m)
puts conv({ "f" => "label" }.to_h { |k, v| [k.to_sym, v.to_sym] }).call(m)
late = Hash.new { |h, k| h[k] = "hidden".to_sym }
puts conv(late).call(m)
puts conv(["f"].zip(["label"]).to_h { |k, v| [k.to_sym, v.to_sym] }).call(m)
puts conv({ f: ["hidden", 1].map { |x| x.is_a?(String) ? x.to_sym : x }.first }).call(m)

class Calc
  def initialize = @s = [3, 4]
  def add = @s.sum
  alias plus add
  def mul = @s.inject(:*)
  alias times mul
end
ops = { first: "plus times".split, last: nil, n: 1 }
ops[:first].each { |o| p Calc.new.public_send(o) }

# (`native_share` is a word of a package's binding; a program's own method of the name takes names as any does)
class Bound
  def foo = 1
  def bar = 2
  class << self
    def keep(*a) = a
    alias native_share keep
  end
  LIST = native_share("foo", "bar")
end
Bound::LIST.each { |m| p Bound.new.send(m) }
