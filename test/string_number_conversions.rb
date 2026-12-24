# spinel: int64
# Rational(), Complex(), Float() and Integer() read their String as CRuby's
# readers do: a `_` only between digits (also in an exponent), a sign with
# no exponent digit, an embedded NUL, trailing whitespace, the polar form,
# and the text named inspected.
def t(lab) = (puts "#{lab} #{yield.inspect}" rescue puts "#{lab} #{$!.class}: #{$!.message}")
%w[1__0 _1 1_ 1e+ 1e- 1e 1e1_0 0.1e1_0 5. 5.e1 1e_1 1.5_ 1/2_ 1_000].each { |s| t("Rational(#{s})") { Rational(s) } }
["1\0", "12\n", "\n12"].each do |s|
  t("Integer(#{s.inspect})") { Integer(s) }
  t("Float(#{s.inspect})") { Float(s) }
  t("Float(#{s.inspect}, exception: false)") { Float(s, exception: false) }
  t("Rational(#{s.inspect})") { Rational(s) }
  t("Complex(#{s.inspect})") { Complex(s) }
  t("Complex(#{s.inspect}, exception: false)") { Complex(s, exception: false) }
end
%w[1@2 1@0 2.5@0 -1@1 1@ @1 1/2@1 1@1/2 1@2x].each { |s| t("#{s}.to_c") { s.to_c }; t("Complex(#{s})") { Complex(s) } }
