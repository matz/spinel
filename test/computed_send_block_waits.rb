# A computed send's block argument is held once for every copy of the send: in
# a literal block another send runs, and beside operands whose types come late.
def say(x) = (puts "arg"; x)

class Conv
  def to_proc = proc { |x| [:conv, x] }
end

class ClassConv
  def self.to_proc = proc { |x| [:class, x] }
end

class User
  def one(*a, **k) = [a, k, yield(1)]
end

# the send in a literal block that each of another send's calls copies
o = User.new
conv = Conv.new
%i[map flat_map].each { |n| p [1, 2].send(n) { |x| o.send([:one][0], &conv) } }
%i[map flat_map].each { |n| p [1, 2].send(n) { |x| User.new.send([:one][0], x, &ClassConv) } }

# a block of more than one kind: the arguments run once
t = proc { |x| [:proc, x] }
%w[map].each { |n| p [3, 1].send(n, *say([]), &t) }
%w[map].each { |n| p [3, 1].send(n, *[], **say({}), &t) }
%w[one].each { |n| p User.new.send(n, *say([1]), &t) }
%w[one].each { |n| p User.new.send(n, say(1), &t) }
%w[one].each { |n| p User.new.send(n, k: say(1), &t) }
t = :to_s
%w[one].each { |n| p User.new.send(n, *say([1]), &t) }
