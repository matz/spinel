# A send by a run-time name in a program that also spells "method" or
# "instance_method": the arm for that name captures a Method, and the other
# arms still get the argument the program wrote.
def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue NameError => e
  puts "#{label}: #{e.class}"
end

class Box
  def go(name, *args) = send(name, *args)
  def one(name) = send(name, "one\n")
  def shout(s) = s.upcase
end

names = ["print", "puts", "shout", "method", "instance_method"]
pick = names[ARGV.size]
show("top") { send(pick, "a\n") }
show("symbol") { send(pick, :sym); puts }
show("method") { method(pick).call("m\n") }
show("object") { Object.new.send(pick, "o\n") }
show("one") { Box.new.one(pick) }
show("go") { Box.new.go(pick, "g\n") }
show("own") { Box.new.send(names[ARGV.size + 2], "shout") }
show("capture") { Box.new.send(names[ARGV.size + 3], "shout").call("x") }
show("capture symbol") { Box.new.send(names[ARGV.size + 3], :shout).call("y") }
show("unknown") { Box.new.send(names[ARGV.size + 3], "nope\n") }
show("unbound") { Box.send(names[ARGV.size + 4], :shout).bind(Box.new).call("z") }
