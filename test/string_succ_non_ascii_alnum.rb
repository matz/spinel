# String#succ takes a non-ASCII letter or digit as an alphanumeric, as
# CRuby's Unicode character types say: only alphanumerics step when there
# is one, a letter or digit above ASCII steps to the next of its kind, and
# a wrap carries into it.
%w[日9 éz a日. Ω9 1日9 ωz ΩZ ٠٩ १९ ９ Ｚｚ ª ºz ½ ²9 a← ←z é日z. ab日 a-9 9-a z-9 zz99zz99].each do |s|
  puts "#{s.inspect} -> #{s.succ.inspect}"
end
s = +"éz"
s.succ!
p s
s = +"日9"
p s.next, s.next!, s
p ("日8".."旦1").to_a
p ("éy".."êb").to_a
p ("Ω8"..).each { |x| break x if x.start_with?("Ϊ") }
p "z\xFFz".b.succ, "é".b.succ, "9\xC3\xA9".b.succ
