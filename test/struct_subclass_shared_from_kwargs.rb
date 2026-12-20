# A shared class method on a Struct base calling `new(**h)` dispatches
# over multiple Struct subclasses with distinct keyword members: each
# subclass's keyword validation must run only inside its own dispatch arm.
class KwOpts < Struct
  def self.from(h)
    new(**h)
  end
end

KwA = KwOpts.new(:a, keyword_init: true) do
  def self.from(h)
    super
  end
end

KwB = KwOpts.new(:b, keyword_init: true) do
  def self.from(h)
    super
  end
end

a = KwA.from({ a: 1 })
b = KwB.from({ b: 2 })
p [a.class, a.a]
p [b.class, b.b]
begin
  KwB.from({ a: 1 })
rescue ArgumentError => e
  puts "bad key raised ArgumentError"
end
