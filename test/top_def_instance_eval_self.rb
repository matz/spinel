# A top-level def's receiverless instance_eval and instance_exec run on the caller's self.
def on_a(&b) = instance_eval(&b)
def on_b(&b) = instance_exec(2, &b)
class Pg
  def self.helper = 40
  def self.go = on_a { helper + 1 }
  def self.go2 = on_b { |x| helper + x }
  def initialize = @n = 7
  def twice = @n * 2
  def go = on_a { twice + @n }
end
p Pg.go, Pg.go2, Pg.new.go
p on_a { self }
def me = on_a { self }
p me
# one with a `&block` and only optional parameters stays reachable from a reopened builtin's method
def opt_block(a = 0, &b)
  x = a + 1
  instance_eval(&b)
end
class Array
  def opt_go = opt_block { 41 }
end
class Hash
  def opt_go = opt_block { 42 }
end
p [1].opt_go, { 1 => 2 }.opt_go, [[3], 4][0].opt_go
