# A loop over a computed list is refused where a constant holds the list's own Strings too, which the program changes
class C
  S = %i[a b].map(&:to_s)
  (S + []).each { |n| define_method(n) { "#{n}" } }
  S[0] << "z"
end
p C.new.a
