# spinel: not-cruby
# eval of a runtime string sent to a receiver cannot run in a compiled
# program: it raises NotImplementedError where it stands.
class K
  def go(s) = self.eval(s)
end
def attempt
  p yield
rescue NotImplementedError
  puts "NotImplementedError"
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end
src = ARGV.empty? ? "1 + 1" : "2"
x = [self, 1][ARGV.size]
attempt { self.eval(src) }
attempt { K.new.go(src) }
attempt { self.send(:eval, src) }
attempt { K.new.send(:eval, src) }
attempt { String.class_eval(src) }
attempt { Integer.module_eval(src) }
attempt { K.new.eval(src) }
attempt { K.new.public_send(:eval, src) }
