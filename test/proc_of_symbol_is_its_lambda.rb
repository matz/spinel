# proc(&sym) and Proc.new(&sym) answer the Symbol's own lambda, whatever the
# Symbol was read from; a Proc or a Method passed the same way answers its own.
def show(q) = p([q.lambda?, q.arity, q.parameters])

x = :upcase
show proc(&x)
show proc(&:upcase)
show Proc.new(&x)
show Proc.new(&:size)
show proc(&:+)
show Kernel.proc(&x)
h = { k: :upcase }
show proc(&h[:k])
v = [:upcase, nil, lambda { |a| a }][ARGV.size]
show proc(&v)
w = [:upcase, nil, proc { |a| a }][ARGV.size + 2]
show proc(&w)

p proc(&x).call("ab"), proc(&:+).call(1, 2), proc(&:-@).call(3)
begin
  proc(&x).call
rescue ArgumentError => e
  puts e.message
end

# one made per round keeps the Symbol of its round
prs = %i[upcase size reverse].map { |o| proc(&o) }
p prs.map { |q| q.call("abc") }, prs.map(&:lambda?)
mixed = [proc { |a| a + 1 }, :succ, method(:Integer)].map { |f| proc(&f) }
p mixed.map { |q| q.call(4) }, mixed.map(&:lambda?)
p %w[a b].map { |s| proc(&s.method(:+)) }.map { |q| q.call("z") }

def take(&b) = b.call(5, 2)
p ["a", "b"].map(&proc(&x)), take(&proc(&:-))

# an operator's Symbol only the run time picks
op = [:+, :-][ARGV.size]
p proc(&op).call(1, 2), op.to_proc.call(3, 4), [1, 2, 3].inject(&proc(&op))
p [1, 2, 3].inject(&op), take(&op), take(&[:<<, :upcase][ARGV.size]), [3, -1].map(&[:-@, :~][ARGV.size])

# ...as a comparator and a fold
cs = [:<=>, nil, proc { |a, b| b <=> a }]
cs.each { |c| p [3, 1, 2].sort(&c), [3, 1, 2].max(&c), [3, 1, 2].minmax(&c) }
ops = [:+, :*, :-]
ops.each { |o| p [1, 2, 3].inject(&o), [1, 2, 3].reduce(10, &o) }
p [1, 2, 4, 5].slice_when(&[:<, :succ][ARGV.size]).to_a
