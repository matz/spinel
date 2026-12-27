# An alias, or a define_method of an instance_method, takes the method its
# old name has where it runs, though the def stands under a condition and
# the name is made again later.
unless ARGV.any?
  class Money
    attr_reader :cents
    def initialize(c) = @cents = c
    def +(o) = Money.new(cents + o.cents)
    def plus_twice(o) = Money.new(cents + o.cents * 2)
  end
end
class Money
  alias_method :plus_without_twice, :+
  alias_method :+, :plus_twice
end
p (Money.new(1) + Money.new(2)).cents, Money.new(1).plus_without_twice(Money.new(2)).cents

class P
  def z(n) = n + 1
  private define_method(:pz, instance_method(:z))
  define_method(:qz, instance_method(:z))
  if ARGV.size < 100 then def z(n) = 0 end
  def via = pz(1)
end
p P.new.via, P.new.qz(5), P.new.z(5)
