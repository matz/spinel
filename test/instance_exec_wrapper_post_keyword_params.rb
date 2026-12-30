# A method whose body is `instance_exec(args, &b)` hands on its own keyword,
# trailing and rest parameters by name, wherever the caller's arguments put them.
class C
  def post(a, b = 2, *c, d, &k) = instance_exec(d, c, b, a, &k)
  def last(a, *b, c, &k) = instance_exec(c, a, &k)
  def rest(a, *b, &k) = instance_exec(b, a, &k)
  def key(k:, j: 3, &b) = instance_exec(k, j, &b)
  def mixed(a, k: "k", &b) = instance_exec(k, a, &b)
  def options(a, **o, &b) = instance_exec(o, a, &b)
end

c = C.new
c.post(1, 9) { |*z| p z }
c.post(1, 5, 9) { |*z| p z }
c.post(1, 5, 6, 9) { |*z| p z }
c.last(1, 2) { |a, b| p [a, b] }
c.last(1, 2, 3, 4) { |a, b| p [a, b] }
c.rest(1) { |a, b| p [a, b] }
c.rest(1, 2, 3) { |a, b| p [a, b] }
c.key(k: 1) { |*z| p z }
c.key(j: 8, k: 1) { |a, b| p [a, b] }
c.mixed("a") { |a, b| p [a, b] }
c.mixed("a", k: "z") { |a, b| p [a, b] }
c.options(1, x: 2) { |a, b| p [a, b] }
