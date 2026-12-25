class Rec; def initialize = (@n = 3); end
class Hooks
  def initialize = (@h = {})
  def on(n, &b) = (@h[n] = b)
  def get(n) = @h[n]
end
class Runner
  def initialize(h) = (@h = h)
  def run(r) = r.instance_exec(&@h)
end
hk = Hooks.new
hk.on(:d) { defined?(@n) }
hk.on(:e) { defined?(@nope) }
rec = Rec.new
p Runner.new(hk.get(:d)).run(rec)
p Runner.new(hk.get(:e)).run(rec)
