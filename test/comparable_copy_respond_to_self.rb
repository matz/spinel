module Comparable
  def me = respond_to?(:me)
end
p Rational(3, 4).me
p Time.at(0).me
p "s".me
p :s.me
