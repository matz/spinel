# transform_values!(&b) and transform_keys!(&b) on a variable, an assignment to one and a call's answer, and an
# Enumerator that a break in the block answers, which is the call's value as it is.
class Reg
  attr_reader :all, :z, :c
  def initialize = @all = { x: { a: 1 }, y: { b: 2 } }
  def make = { a: 5 }
  def call(&b) = make.transform_values!(&b)
  def index(k, &b) = @all[k].transform_values!(&b)
  def chain(&b) = (@z ||= {}).merge!(a: 1).transform_values!(&b)
  def local(&b) = (x = { a: 1 }).transform_keys!(&b)
  def ivar(&b) = (@c ||= { q: 1 }).transform_keys!(&b)
end
r = Reg.new
p r.call { |v| v + 1 }, r.index(:x) { |v| v + 1 }, r.all
p r.chain { |v| v + 2 }, r.z
p r.local { |k| k.to_s }, r.ivar { |k| k.to_s }, r.c
p r.local.class, r.ivar.class, r.c

def once(&b) = (@n = @n.to_i + 1; @h ||= { a: 1 }).transform_values!(&b)
once { |v| v + 1 }
p @n, @h
once
p @n, @h

e = [7, 8].each
x = [{ a: 1 }, 1][ARGV.size]
r = x.transform_values! { |v, k = 1| break e }
p r.equal?(e), r.to_a, x
r = x.transform_values! { |v| break e }
p r.equal?(e), r.to_a, x
