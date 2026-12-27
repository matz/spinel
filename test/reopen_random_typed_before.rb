# A Random asked before the reopening that adds the method raises
# NoMethodError.
x = Random.new(1)
p((x.nz rescue :no))
p((x.two(1) rescue :no2))
begin
  x.late
rescue NoMethodError => e
  p e.name
end
# (the block operand runs ahead of the raise)
begin; x.late(&(puts(:block); nil)); rescue NoMethodError; p :no3; end
begin; x.two(1, &(puts(:block2); nil)); rescue NoMethodError; p :no4; end
bad = ARGV.empty? ? 1 : nil
begin; x.two((puts(:arg); 1), &bad); rescue TypeError; puts :type_error; end
class Random
  def nz = :nz
  def two(a) = [a, seed]
  def late = 1
end
p x.nz, x.two(2), x.late
def go(r) = r.nz
p go(x)
