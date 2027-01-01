# spinel: int64
# spinel: share
# spinel: gc-stress
# Regression test for GC root leaks with Bignum `case` subjects against
# backtick commands and boxed `===` (PM_CASE_EQ) against `$1` and backticks.

def word_poly(i) = i == 0 ? "b" + "c" * 1 : 5

# A 2-arg === keeps PM_CASE_EQ on its non-user-dispatch path while bypassing
# emit_obj_proc_case_eq.
class TwoArgEqq
  def ===(a, b) = a == b
end
p TwoArgEqq.new.===(1, 1)

a = 2**70
b = a + 1
z = 5

case a + 1
when `printf zz` then puts "wrong"
when b then puts "bignum backtick"
else puts "no match"
end

puts(case a + 1
     when `printf #{z}` then "wrong"
     when b then "bignum interp backtick"
     else "no match"
     end)

"xbcx" =~ /(bc)/
puts(word_poly(0) === $1)
puts(word_poly(0) === `printf bc`)
puts(word_poly(0) === `printf #{z}`)
