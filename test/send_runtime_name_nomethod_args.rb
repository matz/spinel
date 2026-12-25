# The NoMethodError of a send by a run-time name names the call's
# arguments (NoMethodError#args), as the literal call's does.
def t(x)
  yield(x)
rescue NoMethodError => e
  p [e.name, e.args, e.receiver.class]
end
n = ARGV.empty? ? :nope : :itself
t(5) { |x| x.send(n, 1, "a") }
t(nil) { |x| x.public_send(n) }
t([1]) { |x| x.__send__(n, [2], 3.5) }
def u(x)
  yield(x)
rescue NoMethodError => e
  p [e.name, e.args]
end
[Object.new, BasicObject.new].each do |o|
  u(o) { |x| x.__send__((ARGV.empty? ? :floor : :itself), 1) }
  u(o) { |x| x.__send__((ARGV.empty? ? :round : :itself), 2) }
end
