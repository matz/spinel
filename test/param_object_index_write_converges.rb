# A parameter that two classes reach, each with its own []=, written with
# String keys and values: the writes are the classes' methods, no evidence
# of a Hash. Narrowed to a String-keyed Hash, the parameter met the objects
# again each round and the fixpoint ran to its cap (the Makefile's
# infer-test checks the compile).
class Resp
  def initialize = @h = {}
  def []=(k, v); @h[k] = v; end
  def deliver(b) = "#{@h.size} #{b}"
end
class Resp2
  def []=(k, v); nil; end
  def deliver(b) = b
end
class App
  def call(req, response)
    response["content-type"] = "text/plain"
    response.deliver("ok")
  end
end
app = App.new
p app.call(1, Resp.new)
p app.call(2, Resp2.new)
