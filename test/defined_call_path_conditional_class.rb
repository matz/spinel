module Q
  def self.q = Q
  class B; end if ARGV.empty?
  class C; end if ARGV.size > 99
  if ARGV.size < 100 then class D; end end
end
p defined?(Q.q::B)
p defined?(Q::B)
p Q.q::B
p defined?(Q.q::C)
p defined?(Q::C)
p defined?(Q.q::D)
p((Q.q::C rescue $!.class))
