# spinel: int64
# spinel: share
# spinel: gc-stress
# `when z` boxes a Complex by a new copy, and the collection that ran freed a
# Bignum subject that only the case held: the compare read freed memory and
# crashed under SPINEL_GC_STRESS=2 (see when_box_gc_root.rb).

z = Complex(1, 0)
a = 2**70
b = a + 1

case a + 1
when z then puts "wrong"
when b then puts "Bignum"
else puts "no match"
end

puts(case a + 1
     when z then "wrong"
     when b then "Bignum"
     else "no match"
     end)
