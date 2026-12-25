# keywords that ruby2_keywords kept, on the way through a call to a method with **nil:
# a method written in C does not pass them on as kept
class A
  def n(x, **nil) = [:n, x]
  define_method(:d) { |x, **nil| [:d, x] }
  def self.s(x, **nil) = [:s, x]
  def y = yield(*$a)
  def z(*r) = n(*r)
  def respond_to_missing?(*) = true
end
class I; def initialize(x, **nil) = @x = x; attr_reader :x; end
class M; def method_missing(m, x, **nil) = [m, x]; def respond_to_missing?(*) = true; end
class Su < A; def n(*r) = super; end
class Sx < A; def n(*) = super(*$a); end
St = Struct.new(:x) { def initialize(x, **nil) = super(x) }
class Cl; def call(x, **nil) = x; def to_proc = method(:call).to_proc; end
class K; def k(x, **o) = [x, o]; def r(*r) = r; def o(x, y = 2, **nil) = [x, y]; end
def t(l)
  $a = [Hash.ruby2_keywords_hash({a: 1})]
  r = begin; yield; rescue ArgumentError, NoMethodError => e; "#{e.class}: #{e.message}"; end
  puts "#{l}: #{r.inspect}"
end
a = A.new
t("direct") { a.n(*$a) }
t("method call") { a.method(:n).call(*$a) }
t("method ()") { a.method(:n).(*$a) }
t("method []") { a.method(:n)[*$a] }
t("method ===") { a.method(:n).===(*$a) }
t("bind_call") { A.instance_method(:n).bind_call(a, *$a) }
t("bind call") { A.instance_method(:n).bind(a).call(*$a) }
t("d method call") { a.method(:d).call(*$a) }
t("d direct") { a.d(*$a) }
t("d bind_call") { A.instance_method(:d).bind_call(a, *$a) }
t("smethod call") { A.method(:s).call(*$a) }
t("to_proc call") { a.method(:n).to_proc.call(*$a) }
t("to_proc yield") { a.y(&a.method(:n)) }
t("instance_exec m") { a.instance_exec(*$a, &a.method(:n)) }
t("send") { a.send(:n, *$a) }
t("__send__") { a.__send__(:n, *$a) }
t("public_send") { a.public_send(:n, *$a) }
t("public_send block") { a.public_send(:n, *$a) { } }
t("send block") { a.send(:n, *$a) { } }
t("public_send missing") { M.new.public_send(:zip, *$a) { } }
t(">> lambda") { (lambda { |x, **nil| x } >> ->(x) { x }).call(*$a) }
t("send d") { a.send(:d, *$a) }
t("new") { I.new(*$a).x }
t("method new") { I.method(:new).call(*$a).x }
t("struct new") { St.new(*$a).x }
t("missing") { M.new.zip(*$a) }
t("missing send") { M.new.send(:zip, *$a) }
t("missing method") { M.new.method(:zip).call(*$a) }
t("proc") { proc { |x, **nil| x }.call(*$a) }
t("lambda") { lambda { |x, **nil| x }.call(*$a) }
t("lambda ()") { lambda { |x, **nil| x }.(*$a) }
t("yield") { a.y { |x, **nil| x } }
t("instance_exec") { a.instance_exec(*$a) { |x, **nil| x } }
t("class_exec") { A.class_exec(*$a) { |x, **nil| x } }
t("curry") { a.method(:n).curry.call(*$a) }
t("curry l") { lambda { |x, **nil| x }.curry.call(*$a) }
t(">>") { (a.method(:n) >> ->(x) { x }).call(*$a) }
t("<<") { (a.method(:n) << ->(*r) { r[0] }).call(*$a) }
t("super z") { Su.new.n(*$a) }
t("super splat") { Sx.new.n }
t("rest z") { a.z(*$a) }
t("obj call") { Cl.new.(*$a) }
t("fiber") { Fiber.new { |x, **nil| x }.resume(*$a) }
t("k direct") { K.new.k(1, *$a) }
t("k method") { K.new.method(:k).call(1, *$a) }
t("k send") { K.new.send(:k, 1, *$a) }
t("r method") { K.new.method(:r).call(*$a) }
t("r send") { K.new.send(:r, *$a) }
t("o method") { K.new.method(:o).call(1, *$a) }
t("o direct") { K.new.o(1, *$a) }
t("plain hash method") { a.method(:n).call(*[{a: 1}]) }
t("kw method") { a.method(:n).call(a: 1) }
t("empty") { $a = [Hash.ruby2_keywords_hash({})]; [(a.method(:n).call(*$a) rescue $!.message), (a.n(*$a) rescue $!.message)] }

# the arguments of a curried call are positional
t("curried") { a.method(:n).curry.call(a: 1) }
t("curried") { a.method(:n).curry.call(*$a) }
t("curried") { K.new.method(:k).curry.call(1, a: 1) }
t("curried") { K.new.method(:k).curry.call(a: 1) }
t("curried") { lambda { |x, **o| [x, o] }.curry.call(1, a: 1) }
t("curried") { lambda { |x, **nil| x }.curry.call(a: 1) }
t("curried") { lambda { |x, y, **o| [x, y, o] }.curry.call(1).call(2, a: 1) }
t("curried") { lambda { |x, y, **o| [x, y, o] }.curry.call(1).call(a: 1) }
