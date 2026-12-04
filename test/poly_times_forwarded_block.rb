# `x.times(&b)` on a receiver that may be an Integer or another value runs
# the block the method was given for each count, also where the method
# tests the block first; a captured Integer#times hands its block on so.
def f(x, &b) = x.times(&b)
v = [3, "a"][ARGV.size]
out = []
f(v) { |i| out << i }
p out

def g(x, &b)
  if b
    x.times(&b)
  else
    x.times
  end
end
out = []
g(v) { |i| out << i }
p out

times = Integer.instance_method(:times)
out = []
times.bind_call(3) { |i| out << i }
p out
out = []
times.bind(2).call { |i| out << i }
p out
out = []
3.method(:times).call { |i| out << i }
p out
