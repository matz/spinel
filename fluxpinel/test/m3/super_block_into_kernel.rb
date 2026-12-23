# super with a block from a method of an object into a method of Kernel or
# BasicObject that takes the block.
def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}"
end
class R
  def then = super
  def yield_self(&b) = super
  def tap = super
  def instance_eval = super
  def instance_exec(*a) = super
  def define_singleton_method(*a) = super
  def loop = super
  def catch(*a) = super
  def public_send(*a) = super
  def send(*a) = super
  def inspect = "R"

  private

  def hidden
    yield
  end
end
r = R.new
t(:then) { r.then { |x| x.class } }
t(:yield_self) { r.yield_self { |x| [x, 1] } }
t(:tap) { r.tap { |x| puts x.class } }
t(:instance_eval) { r.instance_eval { self.class } }
t(:instance_exec) { r.instance_exec(2) { |x| [self.class, x] } }
t(:define_singleton_method) { r.define_singleton_method(:one) { 1 }; r.one }
t(:public_send) { r.public_send(:then) { 4 } }
t(:public_send_private) { r.public_send(:hidden) { 5 } }
t(:send) { r.send(:hidden) { 6 } }
t(:loop) { r.loop { break 7 } }
t(:catch) { r.catch(:z) { throw :z, 8 } }
t(:break_then) { r.then { break 9 } }
t(:break_tap) { r.tap { break 10 } }
t(:raise_then) { r.then { raise ArgumentError } }
def early(r)
  r.then { return 11 }
  12
end
t(:return_then) { early(r) }
class K
  def self.then = super
  def self.tap = super
end
t(:class_then) { K.then { |k| k } }
t(:class_tap) { K.tap { |k| puts k } }
# lambda takes a block written at the super alone
class Handed
  def lambda(&b) = super
end
class Bare
  def lambda = super
end
class Written
  def lambda = super { |a| a }
end
t(:lambda_handed) { Handed.new.lambda { |a, b| 1 } }
t(:lambda_proc) { Handed.new.lambda(&proc { }) }
t(:lambda_bare) { Bare.new.lambda { |a, b| 1 } }
t(:lambda_written) { Written.new.lambda.lambda? }
