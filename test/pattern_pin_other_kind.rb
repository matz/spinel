# A pin of another builtin kind than the subject, and an array or hash
# pattern over a Range, a Rational, a Bignum or a Complex: no match, as
# CRuby's === answers, and the message names what failed.
def t(lab) = (puts "#{lab} #{yield.inspect}" rescue puts "#{lab} #{$!.class}: #{$!.message}")
pin = 5
f = 2.5
s = :k
n = nil
t("str ^pin") { case "ab"
  in ^pin then 1
  else 2
  end }
t("str ^(pin+1)") { case "ab"
  in ^(pin + 1) then 1
  else 2
  end }
t("str ^f") { case "ab"
  in ^f then 1
  else 2
  end }
t("int ^f") { case 5
  in ^f then 1
  else 2
  end }
t("flt ^pin") { case 2.5
  in ^pin then 1
  else 2
  end }
t("sym ^pin") { case :k
  in ^pin then 1
  else 2
  end }
t("sym ^s") { case :k
  in ^s then 1
  else 2
  end }
t("int ^n") { case 5
  in ^n then 1
  else 2
  end }
t("nil ^pin") { case nil
  in ^pin then 1
  else 2
  end }
t("[f]") { case [1]
  in [^f] then 1
  else 2
  end }
t("rng ^pin") { case (1..3)
  in ^(pin + 1) then 1
  else 2
  end }
t("rat ^pin") { case Rational(5, 1)
  in ^pin then 1
  else 2
  end }
t("rat ^pin no") { case Rational(1, 2)
  in ^pin then 1
  else 2
  end }
t("rng arr") { case (1..3)
  in [Integer, *] | {a: Integer} then 1
  else 2
  end }
t("rng =>") { (1..3) => {a:}; :ok }
t("rng => arr") { (1..3) => [x]; :ok }
t("rat =>") { Rational(1, 2) => {a:}; :ok }
t("big =>") { 2**70 => {a:}; :ok }
t("big arr") { case 2**70
  in [x] then x
  in {a:} then a
  else :no
  end }
t("cpx =>") { Complex(1, 2) => [x]; :ok }
t("frng =>") { (1.0..2.0) => {a:}; :ok }
