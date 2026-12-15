# method(:name) on an exception whose class lacks a class-gated accessor
# (KeyError#key, LoadError#path, ...) raises NameError, typed or boxed.
def probe(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue NameError => e
  puts "#{label}: #{e.class} #{e.message.sub(/0x\h+/, "X")}"
end

probe("typed key") { RuntimeError.new("x").method(:key).arity }
probe("typed path") { RuntimeError.new("x").method(:path).arity }
probe("KeyError key") { KeyError.new("x").method(:key).arity }
probe("LoadError path") { LoadError.new.method(:path).arity }
probe("SyntaxError path") { SyntaxError.new.method(:path).arity }
probe("NameError name") { NameError.new("m", :n).method(:name).arity }
probe("NoMethodError args") { NoMethodError.new("m", :n).method(:args).arity }
probe("RuntimeError name") { RuntimeError.new("x").method(:name).arity }
probe("StopIteration result") { StopIteration.new.method(:result).arity }
probe("RuntimeError result") { RuntimeError.new("x").method(:result).arity }
probe("message") { RuntimeError.new("x").method(:message).arity }

mixed = [RuntimeError.new("x"), KeyError.new("k"), LoadError.new, SyntaxError.new, StopIteration.new]
mixed.each do |e|
  probe("#{e.class} key") { e.method(:key).arity }
  probe("#{e.class} path") { e.method(:path).arity }
  probe("#{e.class} result") { e.method(:result).arity }
end

class OwnKey < StandardError
  def key = :own
end

class SubKey < KeyError
  def key = :sub
end

[OwnKey.new, SubKey.new("s"), RuntimeError.new("r")].each do |e|
  probe("#{e.class} key") { e.method(:key).call }
end
probe("OwnKey typed") { OwnKey.new.method(:key).arity }
probe("SubKey typed") { SubKey.new("s").method(:key).arity }
