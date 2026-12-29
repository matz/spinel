# A class method asks its own class for its methods, the inherit flag what
# the run gives, by the name written and by one the run makes.
class A
  def own_thing = 1
  def self.all(g) = instance_methods(g)
  def self.pub(g) = self.public_instance_methods(g)
  def self.once(g) = instance_methods((puts "flag"; g))
  def self.snd(n, g) = send(n, g)
  def self.rst(n, *a) = send(n, *a)
  private def hidden = 2
  protected def shared = 3
end
class B < A
  def b_thing = 2
  private def b_hidden = 4
end
def t(l)
  r = yield
  puts "#{l}: #{%i[own_thing b_thing hidden b_hidden shared].select { |n| r.include?(n) }.inspect} #{r.size < 12}"
end
f = ARGV.size > 3
[f, !f, nil, 3].each do |g|
  t("all #{g.inspect}") { B.all(g) }
  t("all A #{g.inspect}") { A.all(g) }
  t("public #{g.inspect}") { B.pub(g) }
  t("once #{g.inspect}") { B.once(g) }
  t("send #{g.inspect}") { B.snd("INSTANCE_METHODS".downcase.to_sym, g) }
end
t("rest") { B.rst("INSTANCE_METHODS".downcase.to_sym, f) }
t("rest none") { B.rst("INSTANCE_METHODS".downcase.to_sym) }
