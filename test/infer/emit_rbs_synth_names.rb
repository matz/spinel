# --emit-rbs writes only the program's methods: no proc-form clone (each#pf),
# to_enum generator, no-argument to_s sibling, conditional def arm or
# include's hidden copy, none of which RBS can spell or the program wrote.
class Rows
  def initialize(a) = @a = a
  def each(&block)
    return to_enum unless block
    @a.each(&block)
  end
  def to_s(pre = "r") = "#{pre}#{@a.size}"
end
class Keyed
  def initialize(hash = {})
    @h = {}
    hash.each { |k, v| @h[k.to_s] = v }
  end
  def each(&block)
    @h.each(&block)
  end
end
module Loud
  def say = "hi"
end
class Speaker
  include Loud
  def say = super + "!"
  if ENV["SPINEL_TEST_NEVER_SET"]
    def kind = 1
  else
    def kind = 2
  end
end
r = Rows.new([1, 2])
r.each { |x| p x }
p r.each.to_a
p r.to_s
p "#{r}"
p Speaker.new.say
p Speaker.new.kind
Keyed.new(Keyed.new({ a: 1 })).each { |k, v| p [k, v] }
