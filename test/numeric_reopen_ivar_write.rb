# An instance variable written in a method added to Numeric: an Integer or
# a Float raises FrozenError, a program's subclass of Numeric keeps it.
class Numeric
  def blank?
    @h = "" if ARGV.size > 99
    false
  end

  def mark(v)
    @m = v
  end

  def marked
    @m
  end
end

class Money < Numeric
  def initialize(c) = @c = c
  def cents = @c
end

p 0.blank?
p 1.5.blank?
[0, 2.5].each { |v| p v.blank? }
[3, 4.5].each do |v|
  v.mark(1)
rescue FrozenError => e
  p e.class
end
p 7.marked
m = Money.new(5)
p m.mark(9)
p m.marked
p m.cents
