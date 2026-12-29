# The Hash a written list holds, `*[k: 1]`, is a positional argument, no keyword of the call
class R
  def f(*a, **kw) = [a, kw]
  def g(a, k: 0) = [a, k]
end
r = R.new
n = [:f, :g][ARGV.size]
p r.send(n, *[{ k: 1 }]), r.send(n, *[k: 1]), r.send(n, *[k: 1], z: 2), r.send(:g, *[k: 2])
p [3].push(*[k: 1]), [r, r][0].public_send(n, 1, *[2, { "a" => 1 }])
# a double splat of an empty Hash adds none
[{}, { k: 1 }].each { |h| p [3].push(*[1, **h]), r.send(n, *[**h]) }
