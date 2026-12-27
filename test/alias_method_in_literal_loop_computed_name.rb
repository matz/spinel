# A class body's loop over a literal table that calls alias_method with a
# name built from the entry (kramdown's `%w[b strong i].each { |i|
# alias_method("convert_#{i}".to_sym, :convert_em) }`) makes each alias
class C
  def em(x) = "em #{x}"
  %w[b strong i].each do |i|
    alias_method("convert_#{i}".to_sym, :em)
  end
  %w[u s].each { |i| alias_method "al_#{i}", "em" }
  [:x, :y].each { |s| alias_method :"sy_#{s}", :em }
  NAMES = %w[p q].freeze
  NAMES.each { |n| alias_method("#{n}_too".intern, :em) }
end
c = C.new
p c.convert_b(1), c.convert_strong(2), c.convert_i(3)
p c.al_u(4), c.al_s(5), c.sy_x(6), c.sy_y(7), c.p_too(8), c.q_too(9)
p C.instance_methods(false).sort
p C.instance_method(:convert_b).original_name
