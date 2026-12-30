# x.is_a?(Ch), kind_of? and instance_of? read the constant: one that was never
# assigned, its assignment under a condition or further down, is a NameError,
# raised once x ran.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue NameError => e
  puts "#{n}: #{e.message}"
end
Top = String if ARGV.size > 0
Yes = String if ARGV.empty?
module M
  Ch = String if ARGV.size > 0
  Ok = String if ARGV.empty?
  def self.a(x) = x.is_a?(Ch)
  def self.b(x) = x.is_a?(Ok)
end
class Foo; end
Al = Foo if ARGV.size > 0
s = "x"
i = 1
v = ["x", 1, nil][0]
f = Foo.new
t("str bare") { s.is_a?(Top) }
t("str path") { s.is_a?(M::Ch) }
t("int bare") { i.is_a?(Top) }
t("boxed bare") { v.is_a?(Top) }
t("boxed path") { v.is_a?(M::Ch) }
t("obj") { f.is_a?(Al) }
t("obj top") { f.is_a?(Top) }
t("in module") { M.a(s) }
t("kind_of") { s.kind_of?(Top) }
t("instance_of") { s.instance_of?(Top) }
t("array") { [1].is_a?(Top) }
t("nil") { nil.is_a?(Top) }
t("eqq") { Top === s }
t("eqq path") { M::Ch === s }
t("when") { case s when Top then 1 else 2 end }
t("when path") { case s when M::Ch then 1 else 2 end }
t("in") { s in Top }
t("yes") { [s.is_a?(Yes), M.b(s), i.is_a?(Yes), Yes === s] }
t("late") { s.is_a?(Late) }
Late = String
t("late set") { s.is_a?(Late) }
def noisy(x)
  puts "ran"
  x
end
t("if") { if s.is_a?(Top) then 1 else 2 end }
t("unless") { unless s.is_a?(Top) then 1 else 2 end }
t("and") { s.is_a?(Top) && 1 }
t("not") { !s.is_a?(Top) }
t("ternary yes") { s.is_a?(Yes) ? 1 : 2 }
t("recv runs") { noisy(s).is_a?(Top) }
t("recv runs path") { noisy(1).is_a?(::Top) }
t("safe nav") { s&.is_a?(Top) }
t("safe nav nil") { nil&.is_a?(Top) }
t("send") { s.send(:is_a?, Top) }
t("select") { [1, "a"].select { |x| x.is_a?(Top) } }
t("empty select") { [].select { |x| x.is_a?(Top) } }
t("select yes") { [1, "a"].select { |x| x.is_a?(Yes) } }
t("or") { s.is_a?(Yes) || s.is_a?(Top) }
u = ["x", nil][ARGV.size]
w = ARGV.empty? ? nil : "x"
t("nav boxed") { u&.is_a?(Top) }
t("nav nil var") { w&.is_a?(Top) }
t("nav yes") { [u&.is_a?(Yes), w&.is_a?(Yes)] }
