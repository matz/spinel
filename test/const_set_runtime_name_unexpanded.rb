# spinel: not-cruby -- CRuby sets each constant; Spinel raises NotImplementedError for a name it spells or holds
# A const_set loop or macro that is not expanded (the block computes the name, a class of the name is defined
# before the loop, or a class method of the macro's name hides the macro) sets the name the run gives, and a
# name the program reads as written or holds already raises.
def t(l)
  p [l, yield]
rescue NotImplementedError, NameError => e
  puts "#{l}: #{e.class} #{e.message}"
end
begin
  module Computed
    class Base; end
    %w[O_ne].each { |n| const_set(n.sub("_", ""), Class.new(Base)) }
  end
rescue NotImplementedError => e
  puts e.message
end
t("computed") { Computed::One.superclass }
module Held; class Base; end; end
class Held::One; def hi = "old"; end
begin
  module Held
    %w[One].each { |n| const_set(n, Class.new(Base)) }
  end
rescue NotImplementedError => e
  puts e.message
end
t("held") { Held::One.new.respond_to?(:hi) }
module Consts
  def constant(c) = const_set(c, public_send("calc_#{c.to_s.downcase}"))
end
begin
  class Calc
    extend Consts
    def self.calc_size = 1
    define_singleton_method(:constant) { |c| const_set(c, 2) }
    constant :SIZE
  end
rescue NotImplementedError => e
  puts e.message
end
t("hidden") { Calc::SIZE }
