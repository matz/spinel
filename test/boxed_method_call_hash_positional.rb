# a Method object held in a container or a variable, called with a Hash as its
# last positional argument: the Hash is an argument, never keywords
class Sink
  def one(h) = [:one, h]
  def two(a, h) = [:two, a, h]
  def opt(a, h = nil) = [:opt, a, h]
  def kw(a, b = nil, k: 0) = [:kw, a, b, k]
  def rest(*a, **k) = [:rest, a, k]
end
s = Sink.new
H = {"a" => 1}
sym = {k: 5}

ms = {one: s.method(:one), two: s.method(:two), opt: s.method(:opt), kw: s.method(:kw), rest: s.method(:rest), n: 1}
p ms[:one].call(H), ms[:one].call({"b" => 2}), ms[:one].call({k: 1}), ms[:one].call(sym)
p ms[:two].call(1, H), ms[:two].call(H, H)
p ms[:opt].call(1, H), ms[:opt].call(1, sym), ms[:opt].call(sym)
p ms[:kw].call(1, sym), ms[:kw].call(1, k: 5), ms[:kw].call(1, **sym), ms[:kw].call(sym)
p ms[:rest].call(1, sym), ms[:rest].call(1, k: 5), ms[:rest].call(sym), ms[:rest].call(1, H)

def pass(m, *a) = m.call(*a)
p pass(s.method(:one), H), pass(s.method(:one), sym), pass(s.method(:kw), 1, sym), pass(s.method(:rest), sym)

def pick(s, n) = s.method(n)
[:one, :opt, :rest].each { |n| p pick(s, n).call(sym), pick(s, n).to_proc.call(sym), pick(s, n).(H) }

begin
  ms[:one].call(1, sym)
rescue ArgumentError => e
  puts e.message
end
