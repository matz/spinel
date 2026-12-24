# raise asks an object for its exception as rb_check_funcall does: respond_to?, the method, method_missing
def t(n)
  r = yield
  puts "#{n}: value #{r.inspect}"
rescue Exception => e
  puts "#{n}: #{e.class} #{e.message} cause=#{e.cause.inspect}"
end
class RT; def respond_to?(n, p = false) = n == :exception ? false : super; def exception(*) = RuntimeError.new("hidden"); end
class RT1; def respond_to?(n) = n == :exception ? false : super; def exception(*) = RuntimeError.new("hidden"); end
class RTsub < RT; end
module RTm; def respond_to?(n, p = false) = n == :exception ? false : super; end
class RTmod; include RTm; def exception(*) = RuntimeError.new("hidden"); end
class RTpre; prepend RTm; def exception(*) = RuntimeError.new("hidden"); end
class RTyes; def respond_to?(*) = true; def exception(*) = RuntimeError.new("yes"); end
class RTyesno; def respond_to?(*) = true; end
class RTlog; def respond_to?(n, p = :none) = (puts("ask #{n} #{p}"); super(n, p == true)); def exception(*a) = RuntimeError.new("log#{a}"); end
class Priv; def respond_to?(n, p = false) = (p ? true : super); private def exception(*) = RuntimeError.new("private"); end
class Priv2; private def exception(*) = RuntimeError.new("private2"); end
class MM; def method_missing(n, *a) = n == :exception ? RuntimeError.new("mm") : super; end
class MMr; def respond_to_missing?(*) = true; def method_missing(n, *a) = n == :exception ? RuntimeError.new("mmr") : super; end
class MMf; def respond_to_missing?(*) = false; def method_missing(n, *a) = n == :exception ? RuntimeError.new("mmf") : super; end
class MMx; def method_missing(n, *a) = 5; def respond_to_missing?(*) = true; end
class Good; def exception(*a) = (puts("called"); RuntimeError.new("good#{a}")); end
[RT, RT1, RTsub, RTmod, RTpre, RTyes, RTyesno, RTlog, Priv, Priv2, MM, MMr, MMf, MMx, Good].each do |c|
  o = c.new
  t("#{c} raise") { raise o }
  t("#{c} msg") { raise o, "m" }
  t("#{c} cause") { raise o, cause: IOError.new("c") }
  t("#{c} fiber") { Fiber.new { Fiber.yield }.tap(&:resume).raise(o) }
  t("#{c} thread") { x = Thread.new { sleep }; x.report_on_exception = false; Thread.pass until x.stop?; x.raise(o); x.join }
  t("#{c} dead") { x = Thread.new { }; x.join; x.raise(o) }
end
s = Object.new
def s.respond_to?(n, p = false) = false
def s.exception = RuntimeError.new("s")
t("singleton") { raise s }
t("class") { raise Class.new { def self.exception(*) = RuntimeError.new("cls"); def self.respond_to?(*) = false } }
t("text") { raise Class.new { def to_str = "txt" }.new }
t("text msg") { raise Class.new { def to_str = "txt" }.new, "m" }
t("text cause") { raise Class.new { def to_str = "txt" }.new, cause: IOError.new("c") }
t("text fiber") { Fiber.new { Fiber.yield }.tap(&:resume).raise(Class.new { def to_str = "txt" }.new) }
