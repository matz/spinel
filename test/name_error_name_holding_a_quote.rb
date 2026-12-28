# A method name may hold a quote: NameError#name is the whole name, not the text up to it.
def t(label)
  yield
  puts "#{label}: no error"
rescue NameError => e
  puts "#{label}: #{e.class} #{e.name.inspect} #{e.message}"
end

class Shy
  private define_method(:"it's") { 1 }
end

t("boxed capture") { [1, "s"][0].method(:"a'b") }
t("object capture") { Object.new.method(:"a'b") }
t("send") { Object.new.send(:"a'b") }
t("boxed send") { [nil, 1][0].send(:"a'b") }
t("public_send of a private") { Shy.new.public_send(:"it's") }
t("quote last") { Object.new.send(:"a'") }
t("quote first") { Object.new.send(:"'a") }
t("the message's own words") { Object.new.send(:"a' for b") }
t("an ordinary name") { Object.new.send(:plain) }

# ...and the receiver's text may hold one too, where a program names its class so: none of it is the name.
class Odd
  def self.name = "X' for Y"
  private def hidden = 1
end
computed = ["plain", "other"][0]
t("odd receiver: send") { Odd.new.send(computed) }
t("odd receiver: literal send") { Odd.new.send(:plain) }
t("odd receiver: boxed send") { [Odd.new, 1][0].send(computed) }
t("odd receiver: public_send of a private") { Odd.new.public_send(:hidden) }
t("odd receiver: a call") { [Odd.new, 1][0].plain }
t("odd receiver: a quoted name") { Odd.new.send(:"a'b") }
t("odd receiver: a name with the message's own words") { Odd.new.send(:"a' for b") }
t("odd class: send") { Odd.send(computed) }
t("odd receiver: each") { [Odd.new, 1][0].each { } }
t("odd receiver: plus") { [Odd.new, 1][0] + 1 }
# (main's message holds an address, so only the name is shown)
def n(label)
  yield
rescue NameError => e
  puts "#{label}: #{e.name.inspect}"
end
n("main capture, the message's own words") { method(:"a' for b") }
t("object capture, the message's own words") { Object.new.method(:"a' for b") }

# An Enumerator that raises only when walked keeps its error's name to itself.
def make(x) = x.enum_for
pair = [Object.new, [1, 2]]
made = make(pair[0])
n("a later capture") { method(:zzz) }
t("the walk itself") { made.to_a }
t("a later send") { Object.new.send(:plain) }
