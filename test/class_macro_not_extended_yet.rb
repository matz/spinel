# A call before the class extends the macro's module does not reach it: the
# call is not expanded, and raises NoMethodError where it runs.
module Consts
  def constant(c) = const_set(c, public_send("calc_#{c.to_s.downcase}"))
end
class Calc
  def self.calc_size = 1
  begin
    constant :SIZE
  rescue NoMethodError => e
    puts e.message
  end
  extend Consts
end
p Calc.const_defined?(:SIZE)
