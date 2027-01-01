# A send with a block reaches a top-level def, a private method of Object, on a
# receiver of any class.
def twice(x)
  yield x
  yield x + 1
end
def held(x, &b) = b.call(x) + 1
def pass(x, &b) = [x, 2].map(&b)
class A
  def go(o) = o.send(:twice, 1) { |v| p [:go, v] }
end
class B
  def respond = 1
end
A.new.go(B.new)
A.new.go([1])
A.new.go("s")
A.new.go(nil)
x = +"seen"
p "s".send(:held, 3) { |v| x << v.to_s; v }
p x
p :a.__send__(:pass, 3) { |v| v * 2 }
b = proc { |v| p v }
5.send(:twice, 7, &b)
r = {a: 1}.send(:twice, 1) { |v| break v + 40 }
p r
def mk = (puts "made"; Object.new)
mk.send(:twice, 1) { |v| p v }
begin
  5.public_send(:twice, 7) { |v| p v }
rescue NoMethodError => e
  puts e.message
end
begin
  5.send(:twice) { |v| p v }
rescue ArgumentError => e
  puts e.message
end
[1, "a"].each { |o| o.send(:twice, 3) { |v| p v } }
%i[twice].each { |m| 5.send(m, 1) { |v| p v } }
