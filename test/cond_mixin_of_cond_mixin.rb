# A module mixed in under a condition brings along the modules its own body
# mixed in under a condition: in front of it for a prepend, behind it for an
# include.
YES = ARGV.empty?
module Q; def hi = "q" + super; def yo = "yo"; end
module R; def hi = "r" + super; end

module Both
  prepend Q if YES
  prepend R if YES
  def hi = "p" + super
end
module None
  prepend Q if !YES
  def hi = "p" + super
end
module Behind
  include Q if YES
  include R unless YES
  def hi = "p" + super
end
module Deep
  if YES
    prepend Both
  end
  def hi = "d" + super
end

class A; prepend Both if YES; def hi = "k"; end
class B; prepend Both if !YES; def hi = "k"; end
class C; prepend None if YES; def hi = "k"; end
class D; prepend Behind if YES; def hi = "k"; end
class E; prepend Deep if YES; def hi = "k"; end
class Base; def hi = "b"; end
class F < Base; include Both if YES; def hi = "k" + super; end
class G < A; end

[A, B, C, D, E, F, G].each do |k|
  o = k.new
  puts "#{k} #{o.hi} #{o.respond_to?(:yo)} #{k.include?(Q)} #{k.include?(R)}"
end
p A.ancestors.first(4), D.ancestors.first(4), E.ancestors.first(5)
p Both.ancestors
