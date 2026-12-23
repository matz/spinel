# Kernel#String given a keyword hash takes it as its one positional
# argument; its answer is a String wherever it is used, also in the arm a
# send by a run-time name on self has for the name String.
class KsWidget
  def check_gadget!(opts)
    opts[:force] ? "forced" : "plain"
  end

  def go(kind)
    send(kind.to_sym, force: true)
  end
end

w = KsWidget.new
p w.go(ARGV[0] || "check_gadget!")
p w.go(ARGV[1] || "String")

s = String(force: true)
p s
t = String(force: true) + "!"
p t
p [String(a: 1), 2]
