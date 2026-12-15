# A builtin's private method's Method on a value known only at run time answers by the value's class (a
# Regexp, an exception, an IO ...), and unbind.bind to a value of the same class gives the same Method
class MyErr < StandardError; end
vals = [/a/, ArgumentError.new("x"), NameError.new("n"), MyErr.new, Errno::ENOENT.new, KeyError.new, Struct.new(:a).new(1), $stdout, 1..2, "s", Object.new]
vals.each do |v|
  m = v.method(:initialize)
  p [m.owner, m.arity, m.parameters]
  puts m.inspect.sub(/0x\h+/, "X").sub(/ \S+:\d+>\z/, ">")
end
vals.each do |v|
  m = v.method(:initialize_copy)
  p [m.owner, m.arity, m.parameters]
  puts m.inspect.sub(/0x\h+/, "X").sub(/ \S+:\d+>\z/, ">")
end
vals.each do |v|
  m = v.method(:respond_to_missing?)
  p [m.owner, m.arity, m.parameters]
  puts m.inspect.sub(/0x\h+/, "X").sub(/ \S+:\d+>\z/, ">")
end
b = [].method(:initialize).unbind.bind([2])
p b.class, b.owner, b.arity, b.parameters, b.receiver
p b
c = Array.instance_method(:initialize).bind([3])
p c.owner, c.receiver, c
d = "x".method(:initialize_copy).unbind.bind("y")
p d.owner, d.arity, d
e = /a/.method(:initialize).unbind.bind(/b/)
p e.owner, e
