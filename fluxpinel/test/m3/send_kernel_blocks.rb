def try
  yield
rescue NoMethodError, ArgumentError => e
  p [e.class, e.message]
end

def made(&) = send(:proc, &)
pr = made { |x| x }
p pr.class, pr.lambda?, pr.call(4)
pr = send(:proc) { |a, b| [a, b] }
p pr.lambda?, pr.call([1, 2]), pr.arity

l = send(:lambda) { |x| next x + 1 }
p l.lambda?, l.call(5)
try { l.call }
p __send__(:lambda) { }.lambda?, __send__(:proc) { }.lambda?
l = send(:lambda) { return 6 }
p l.call

# lambda takes a literal block, or a lambda
def given(&) = send(:lambda, &)
try { given { 1 } }
p send(:lambda, &->(x) { x }).lambda?
same = proc { 1 }
p send(:proc, &same).equal?(same)
try { send(:proc) }
try { send(:lambda) }

# other receivers
class Maker
  def build = send(:proc) { self.class }
  def self.build = send(:lambda) { self }
end
p Maker.new.build.call, Maker.build.call, Maker.build.lambda?
p 5.send(:proc) { 3 }.call, "s".send(:lambda) { 4 }.call, [].send(:proc) { 5 }.call
p Object.new.send(:lambda) { |x| x }.lambda?, Kernel.send(:lambda) { }.lambda?
p Struct.new(:a).new(1).send(:proc) { 6 }.call, nil.send(:proc) { 7 }.call
try { 5.public_send(:proc) { 3 } }
try { 5.public_send(:lambda) { 3 } }

# a break in the Proc has no call to end
begin
  send(:proc) { break 1 }.call
rescue LocalJumpError => e
  p e.message
end

p send(:catch, :done) { throw :done, 8 }
p 5.send(:catch) { |tag| throw tag, 9 }
p send(:at_exit) { puts "at exit" }.class

# a method of the program with the name comes first
class Own
  def proc = [:own, yield]
  private def lambda = [:hidden, yield]
end
p Own.new.send(:proc) { 1 }, Own.new.send(:lambda) { 2 }
