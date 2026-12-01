# A bare call in an Object method runs main's singleton method where self is
# main, and Object's chain (or the raise) on any other self.
def self.helper = :main
def self.top_obj = :main
def self.format(*a) = :main
def self.num = 7
def self.arr(x) = [:main, x]
def self.blk(&b) = [:main, b.call]

class Foo; end

class Object
  def h_paren = helper()
  def h_vcall = helper
  def top_obj = :obj
  def h_own = top_obj
  def h_kernel = format("%d", 1)
  def h_typed = num + 1
  def h_arr = arr(1)
  def h_blk = blk { 5 }
  def h_block = [1, 2].map { |x| arr(x) }
  def h_deep = h_deep2
  def h_deep2 = helper
  def h_send = send(:helper)
  def h_two = [arr(1), num]
  def h_rescue = (helper rescue :rescued)
end

o = Object.new
%i[h_paren h_vcall h_own h_kernel h_typed h_arr h_blk h_block h_deep h_send h_two h_rescue].each do |m|
  p [m, (send(m) rescue $!.class), (o.send(m) rescue $!.class), (Foo.new.send(m) rescue $!.class)]
end
p h_typed + 1
p instance_eval { h_vcall }
p((o.instance_eval { h_vcall } rescue $!.class))
[self, o, nil, 5].each { |x| p((x.h_paren rescue $!.class)) }
