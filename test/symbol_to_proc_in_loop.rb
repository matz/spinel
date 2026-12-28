# s.to_proc and m(&s) keep the Symbol of the pass they were made in: a while
# has no block to make the variable anew.
class Keep
  def initialize = @l = []
  def add(&b) = @l << b
  def run(v) = @l.map { |q| q.call(v) }
end
names = %w[upcase size reverse]
ps = []
i = 0
while i < 3
  s = names[i].to_sym
  ps << s.to_proc
  i += 1
end
p ps.map { |q| q.call("ab") }
syms = [:upcase, :size, :reverse]
qs = []
i = 0
until i == 3
  s = syms[i]
  qs.push(s.to_proc)
  i += 1
end
p qs.map { |q| [q.call("ab"), q.lambda?, q.arity] }
k = Keep.new
i = 0
while i < 3
  s = names[i].to_sym
  k.add(&s)
  i += 1
end
p k.run("ab")
def made(syms)
  out = []
  i = 0
  loop do
    break if i == 3
    j = 0
    while j < 1
      s = syms[i]
      out << s.to_proc
      j += 1
    end
    i += 1
  end
  out
end
p made(syms).map { |q| q.call("xy") }
mixed = [:upcase, "x".method(:+), :size]
o = []
n = 0
begin
  o << mixed[n].to_proc
  n += 1
end while n < 3
p o.map { |q| q.call("q") }
h = {}
n = 0
while n < 3
  e = syms[n]
  h[e] = e.to_proc >> :to_s.to_proc
  n += 1
end
p h.map { |a, b| [a, b.call("mn")] }
tries = 0
r = []
begin
  s = syms[tries]
  r << s.to_proc
  tries += 1
  raise "x" if tries < 3
rescue
  retry
end
p r.map { |q| q.call("ab") }
