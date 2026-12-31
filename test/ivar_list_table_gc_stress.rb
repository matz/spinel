# spinel: gc-stress
# Receiver and result array rooting in dynamic-table, main, and class instance_variables.

class DynIvar
  def initialize(flag)
    @x = "base" if flag
  end
  def bump = (@x = "next")
end

class ClassWithRange
  @r = 1..5
  def self.r = @r
end

class ClassDynHost; end

@top_a = 1
top_k = :"@top_dyn"
self.instance_variable_set(top_k, 2)

6.times do |i|
  d = DynIvar.new(i.even?)
  k = :"@extra"
  d.instance_variable_set(k, i) if i % 3 == 0
  p [:dyn, i, d.instance_variables]
end

4.times { |i| p [:main, i, self.instance_variables] }

dyn_cls = [ClassDynHost, 1][0]
dyn_cls.instance_variable_set(:@host, 1)
rng_cls = [ClassWithRange, 1][0]
4.times { |i| p [:cls, i, rng_cls.instance_variables] }
