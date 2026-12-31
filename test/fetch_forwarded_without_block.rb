# fetch called by name, with the caller's arguments, keywords and block handed on, on values of unknown type
class Own
  def fetch(*a, **kw) = block_given? ? yield(a) : [:own, a, kw]
end
def by_name(o, m, *a, **kw, &b) = o.__send__(m, *a, **kw, &b)
def anonymous(o, m, *, **, &) = o.public_send(m, *, **, &)
def nested(o, *a, **kw, &b) = by_name(o, :fetch, *a, **kw, &b)
def direct(o, *a, **kw, &b) = o.fetch(*a, **kw, &b)
def beside(o, *a, &b) = [o.fetch(*a), o.fetch(1), b ? b.call(0) : yield_none(o)]
def yield_none(o) = o.fetch(1)
def own_call(o, &b) = [o.fetch(1), b.call(o.fetch(1))]
def show(n)
  puts "#{n}: #{yield.inspect}"
rescue IndexError, ArgumentError, NoMethodError => e
  puts "#{n}: #{e.class}: #{e.message}"
end

nothing = nil
found = proc { |x| [:proc, x] }
[[6, 7], Own.new, { 1 => :x }].each do |o|
  show("by name") { by_name(o, :fetch, 1) }
  show("missing") { by_name(o, :fetch, 9) }
  show("default") { by_name(o, :fetch, 9, :d) }
  show("default unused") { by_name(o, :fetch, 1, :d) }
  show("block") { by_name(o, :fetch, 9) { |x| [:blk, x] } }
  show("block unused") { by_name(o, :fetch, 1) { |x| [:blk, x] } }
  show("nil block") { by_name(o, :fetch, 1, &nothing) }
  show("proc") { by_name(o, :fetch, 9, &found) }
  show("no arguments") { by_name(o, :fetch) }
  show("anonymous") { anonymous(o, :fetch, 1) }
  show("anonymous block") { anonymous(o, :fetch, 9) { |x| [:blk, x] } }
  show("nested") { nested(o, 1) }
  show("nested block") { nested(o, 9) { |x| [:blk, x] } }
  show("direct") { direct(o, 1) }
  show("direct missing") { direct(o, 9) }
  show("beside a block") { beside(o, 1) { |x| [:blk, x] } }
  show("beside a proc") { beside(o, 1, &found) }
  show("beside none") { beside(o, 1) }
  show("own call") { own_call(o) { |x| [:blk, x] } }
  show("own call, proc") { own_call(o, &found) }
end
