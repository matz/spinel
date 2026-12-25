# A send of to_proc by its literal name on a value only the run time knows is the call
# written without send: a Symbol's to_proc is its lambda.
h = { cb: :upcase, n: 1 }
p h[:cb].__send__(:to_proc).call("b")
class V
  def initialize(o = {}) = (@o = o)
  def cb = @o[:cb].to_proc
  def cb2 = @o[:cb].__send__(:to_proc)
end
p V.new(cb: :upcase).cb.call("x")
p V.new(cb: :upcase).cb2.call("y")
p [:size, 1][0].public_send(:to_proc).call("abc")
p [->(x) { x * 2 }, 1][0].send(:to_proc).call(4)
