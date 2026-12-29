# raise, fail, throw, exit and abort reached by a send of a run-time name,
# with a splat and with a receiver written out.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue Exception => e
  puts "#{label}: #{e.class} #{e.message}"
end

class Plain
  def list(name, *args) = send(name, *args)
  def one(name, a) = send(name, a)
  def none(name) = __send__(name)
  def after(name, *args) = send(name, ArgumentError, *args)
end
class Owns
  def raise(*a) = [:own, a]
  def list(name, *args) = send(name, *args)
end

NAMES = %w[raise fail throw exit list]
def pick(name) = NAMES[NAMES.index(name)]

pl = Plain.new
t("one") { pl.one(pick("raise"), "x") }
t("none") { pl.none(pick("raise")) }
t("list 0") { pl.list(pick("raise")) }
t("list 1") { pl.list(pick("raise"), KeyError) }
t("list 2") { pl.list(pick("raise"), ArgumentError, "x") }
t("fail") { pl.list(pick("fail"), TypeError, "y") }
t("after") { pl.after(pick("raise"), "z") }
t("throw") { catch(:a) { pl.list(pick("throw"), :a, 5) } }
t("exit") { pl.list(pick("exit"), 2) }
t("own") { Owns.new.list(pick("raise"), 1, 2) }
t("top") { send(pick("raise"), "top") }
t("Integer") { 3.send(pick("raise"), TypeError, "int") }
t("nil") { nil.send(pick("throw"), :b) }
t("object") { Object.new.send(pick("fail"), "obj") }
t("public") { 3.public_send(pick("raise"), "no") }
