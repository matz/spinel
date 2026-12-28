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
