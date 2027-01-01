# $. after Kernel#gets is ARGF's count, which `$. = n` sets (the next line
# is n + 1); a whole-stream ARGF.read leaves it as it was. `$. = n` as a
# value is n. An alias of an alias of a special reads the special.
$. = 100
gets
p $.
p($. = 7)
gets
p $.
ARGF.read
p $.
alias $in_one $<
alias $in_two $in_one
p $in_two.class
alias $err_one $!
alias $err_two $err_one
begin
  raise "z"
rescue
  p $err_two.message
end
