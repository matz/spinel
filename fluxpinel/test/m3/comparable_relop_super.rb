class Rank
  include Comparable
  def <=>(other) = 2 <=> other
  def <(other) = [:lt, super]
  def <=(other) = [:le, super]
  def >(other) = [:gt, super]
  def >=(other) = [:ge, super]
  def ==(other) = [:eq, super]
end

r = Rank.new
[1, 2, 3].each { |x| p [r < x, r <= x, r > x, r >= x, r == x] }
begin
  p r < nil
rescue ArgumentError => e
  p e.message
end

class Plain
  def <(other) = super
end
begin
  p Plain.new < 2
rescue NoMethodError => e
  p e.name
end

module Older
  def ==(other) = super
end
class Earlier
  include Older
  include Comparable
  def <=>(other) = 0
end
e = Earlier.new
p Older.instance_method(:==).bind_call(e, 2)
