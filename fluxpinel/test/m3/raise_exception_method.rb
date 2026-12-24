# raise of an object that is no exception, by its method exception
class Ob; def exception(*a) = RuntimeError.new(a.empty? ? "none" : a.join(",")); end
def t; yield; rescue Exception => e; p [e.class, e.message, e.cause&.message]; end
t { raise Ob.new }
t { raise Ob.new, "msg" }
t { raise Ob.new, "msg", ["bt:1"] }
class Bad; def exception(*) = 5; end
t { raise Bad.new }
t { raise 5 }
class Pv; private def exception(*) = RuntimeError.new("pv"); end
t { raise Pv.new }
class Kl; def self.exception(*a) = ArgumentError.new(a.inspect); end
t { raise Kl }
t { raise Kl, "x" }
class Mm; def respond_to_missing?(n, i) = n == :exception; def method_missing(n, *a) = n == :exception ? IOError.new("mm") : super; end
t { raise Mm.new }
t { begin; raise "c"; rescue; raise Ob.new; end }
t { raise Ob.new, cause: RuntimeError.new("given") }
t { Thread.new { Thread.current.report_on_exception = false; raise Ob.new, "th" }.join }
t { Fiber.new { Fiber.yield }.tap(&:resume).raise(Ob.new) }
class Ig; def exception(*) = RuntimeError.new("own"); end
begin; raise Ig.new, "msg", ["bt:1"]; rescue => e; p e.message, e.backtrace; end
begin; raise Ob.new, "msg", ["bt:2"]; rescue => e; p e.message, e.backtrace; end
t { t = Thread.new { Thread.current.report_on_exception = false; sleep }; Thread.pass until t.stop?; t.raise(Ob.new, "tr"); t.join }
t { Fiber.new { Fiber.yield }.tap(&:resume).raise(Ob.new, "fr") }
t { Fiber.new { Fiber.yield }.tap(&:resume).raise(5) }
def nl; raise Class.new { def exception(*) = throw(:out, 7) }.new; end
p catch(:out) { nl }
class Ex; def exception(*) = raise("inner"); end
t { raise Ex.new }

# a cause given, a return out of the methods, and values with a method exception of the program
def tell(n); r = yield; puts "#{n}: value #{r.inspect}"; rescue Exception => e; puts "#{n}: #{e.class} #{e.message[0, 60]} cause=#{e.cause&.message.inspect}"; end
class Integer; def exception(*a) = RuntimeError.new("int #{a.inspect}"); end
class Symbol; def exception(*a) = RuntimeError.new("sym"); end
tell("1a") { raise 5 }
tell("1b") { raise 5, "m" }
tell("1c") { raise :s }
tell("1d") { raise 2.5 }
tell("1e") { raise nil }
class Rm; def respond_to_missing?(n, i) = (begin; raise "inner"; rescue => e; $seen = e.cause&.message; end; n == :exception); def method_missing(n, *a) = n == :exception ? IOError.new("mm") : super; end
tell("2") { begin; raise Rm.new, cause: RuntimeError.new("given"); rescue => e; [e.class, e.cause&.message, $seen]; end }
class Rn; def initialize(&b) = @b = b; def respond_to_missing?(n, i) = n == :exception ? @b.call : super; end
def nlr = raise(Rn.new { return 7 })
tell("3") { nlr }
class Exb; def initialize(&b) = @b = b; def exception(*) = @b.call; end
def nle = raise(Exb.new { return 8 }, cause: RuntimeError.new("stale"))
tell("4") { x = nle; begin; raise "next"; rescue => e; [x, e.cause&.message]; end }
class Sb < StandardError; def set_backtrace(b) = (begin; raise "in sb"; rescue => e; $sb = e.cause&.message; end; super); end
class Es; def exception(*) = Sb.new("sb"); end
tell("5") { begin; raise Es.new, "m", ["bt:1"], cause: RuntimeError.new("given5"); rescue => e; [e.class, e.cause&.message, $sb, e.backtrace]; end }
tell("5b") { begin; raise Es.new, cause: RuntimeError.new("given5"); rescue => e; [e.class, e.cause&.message, $sb]; end }
class Bi < StandardError; def exception(*) = ($n = $n.to_i + 1; 5); end
class Bc < StandardError; def self.exception(*) = ($m = $m.to_i + 1; 5); end
def fb = Fiber.new { Fiber.yield }.tap(&:resume)
tell("6a") { fb.raise(Bi.new("x"), "m") }; tell("6a n") { $n }
tell("6b") { fb.raise(Bc) }; tell("6b n") { $m }
tell("6c") { raise Bi.new("x"), "m" }; tell("6c n") { $n }
tell("6d") { raise Bc }; tell("6d n") { $m }
class Np; def self.exception(*a) = ArgumentError.new("np #{a}"); def self.new(*) = ($made = true; super()); end
tell("7a") { fb.raise(Np) }; tell("7a made") { $made }
tell("7b") { fb.raise(Np, "q") }
tell("7c") { raise Np }
class Nq; end
tell("7d") { fb.raise(Nq) }
tell("7e") { raise Nq }
tell("7f") { fb.raise(String) }
tell("7g") { th = Thread.new { Thread.current.report_on_exception = false; sleep }; Thread.pass until th.stop?; th.raise(Np, "th"); th.join }
tell("8") { fb.raise(5) }
tell("9") { fb.raise(Exb.new { ArgumentError.new("fx") }, cause: RuntimeError.new("fc")) }
