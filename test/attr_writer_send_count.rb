# An attribute's writer sent another count of arguments than one raises, and
# its operands run first; it stored the first argument, or an empty slot.
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue ArgumentError, NoMethodError, FrozenError => e
  puts "#{l} #{e.class} #{e.message.gsub(/0x\h+/, '')}"
end
def say(x) = (print x, " "; x)
class Row
  attr_accessor :size, :name, :any
  class << self; attr_accessor :size; end
end
class Sub < Row; end
S = Struct.new(:a, :b)
r = Row.new; r.size = 3; r.name = "n"; r.any = 1; r.any = "x"
t(1) { r.public_send(:size=, 1, 2) }
t(2) { r.public_send(:size=) }
t(3) { r.send(:name=, "a", "b") }
t(4) { r.send(:any=, "a", "b") }
t(5) { r.send(:any=); 5 }
t(6) { r.send(:size=, 1, 2); 6 }
t(7) { r.__send__(:name=); 7 }
t(8) { say(r.size); r.send(:size=, say(4), say(5)); 8 }
p r.size, r.name, r.any
Row.size = 1
t(9) { Row.public_send(:size=, 1, 2) }
t(10) { Row.public_send(:size=); 10 }
p Row.size
s = Sub.new; s.size = 7
t(11) { s.send(:size=, 1, 2) }
p s.size
st = S.new(1, 2)
t(12) { st.send(:a=, 1, 2) }
t(13) { st.send(:a=); 13 }
p st
f = Row.new; f.size = 1; f.freeze
t(14) { f.send(:size=, 1, 2) }
t(15) { f.send(:size=, 1) rescue $!.class }
t(16) { r.send(:size=, 1, k: 2) }
t(17) { r.send(:any=, k: 2) }
p r.any, r.size
t(18) { r&.send(:size=, 1, 2) }
