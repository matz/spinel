# equal? and eql? of a Proc, a Method and a Regexp with an argument read out of a mixed Hash,
# with nil, and with a value of another class.
def take(&b) = b

class Hooks
  def initialize = @all = {}
  def on(name, &b)
    @all[name] = b
    @all[:last] = name
    b
  end
  def same?(name, b) = b.equal?(@all[name])
end
h = Hooks.new
b = h.on(:a) { 1 }
p h.same?(:a, b), h.same?(:last, b), h.same?(:none, b)

b = take { 1 }
d = b.dup
h = { a: b, d: d, n: 3 }
p b.equal?(h[:a]), b.equal?(h[:d]), b.equal?(h[:n]), b.equal?(h[:none])
p b.eql?(h[:a]), b.eql?(h[:d]), b.eql?(h[:n]), b.eql?(h[:none])
p b.equal?(nil), b.equal?(3), b.eql?("x"), b.eql?(nil)
none = take
p none.equal?(nil), none.equal?(h[:none]), none.equal?(h[:n]), none.eql?(h[:none])

m = 3.method(:+)
h = { a: m, o: 3.method(:+), n: 3 }
p m.equal?(h[:a]), m.equal?(h[:o]), m.equal?(h[:n]), m.equal?(nil)
p m.eql?(h[:a]), m.eql?(h[:o]), m.eql?(h[:n]), m.eql?(nil)

r = /a/
h = { a: r, o: Regexp.new("a"), x: /b/, n: 3 }
p r.equal?(h[:a]), r.equal?(h[:o]), r.equal?(h[:n]), r.equal?(nil)
p r.eql?(h[:a]), r.eql?(h[:o]), r.eql?(h[:x]), r.eql?(h[:n]), r.eql?(nil)
