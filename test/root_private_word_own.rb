# A builtin class's own method stays public after Object's word makes it private
def t(l); r = yield; puts "#{l}: #{r.inspect}"; rescue Exception => e; puts "#{l}: #{e.class}: #{e.message}"; end
class Object; private :to_s, :inspect, :==, :dup, :freeze, :nil?; end
t(1) { 1.to_s }
t(2) { "a".to_s }
t(3) { :a.to_s }
t(4) { nil.to_s }
t(5) { [1].inspect }
t(6) { {a: 1}.inspect }
t(7) { 1 == 1 }
t(8) { "a".dup }
t(9) { [1].freeze }
t(10) { nil.nil? }
