# ...where a class above or below has the hook, and for writers, operators and sends
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue NameError => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class A
  def self.method_missing(n, *a) = "A #{n} #{a}"
end
class B < A
  def self.h = zzz
  def self.set = self.color = 3
  def self.set2 = (self.color = 3)
  def self.op = self + 1
  def self.idx = self[1]
end
class C < B
  def self.method_missing(n, *a) = "C #{n} #{a}"
end
class D < C; end
t("inherited hook") { B.h }
t("grandchild's hook") { C.h }
t("great grandchild") { D.h }
t("writer") { B.set }
t("operator") { B.op }
t("index") { B.idx }
class E
  def self.h = zzz
  t("too early") { E.h }
  def self.method_missing(n, *a) = "E #{n}"
end
class F
  def self.method_missing(n, *a)
    return other(n) if n == :zzz
    "F #{n} #{a}"
  end
  def self.h = zzz
end
t("hook calls on") { F.h }
class G
  def self.method_missing(n, *a) = n == :zzz ? 1 : nil
  def self.h = zzz + 1
  def self.dflt(x = yyy) = x
  def self.send_it = send(:zzz)
  def self.psend = public_send(:zzz)
end
t("sum") { G.h }
t("default") { G.dflt }
t("send") { G.send_it }
t("public_send") { G.psend }
t("respond_to?") { G.respond_to?(:zzz) }
