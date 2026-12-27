# What a method's yield answers is asked of every block it is called with:
# one that answers nil, or an Integer, after more than 32 that answer a String.
class Bag
  attr_reader :kept
  def initialize(*a) = @a = a
  def each
    @a.each { |x| @kept = yield x }
    self
  end
end
def last_of(n) = (r = yield n; r)
b = Bag.new(1, 2)
b.each { |x| "s1" + x.to_s }
b.each { |x| "s2" + x.to_s }
b.each { |x| "s3" + x.to_s }
b.each { |x| "s4" + x.to_s }
b.each { |x| "s5" + x.to_s }
b.each { |x| "s6" + x.to_s }
b.each { |x| "s7" + x.to_s }
b.each { |x| "s8" + x.to_s }
b.each { |x| "s9" + x.to_s }
b.each { |x| "s10" + x.to_s }
b.each { |x| "s11" + x.to_s }
b.each { |x| "s12" + x.to_s }
b.each { |x| "s13" + x.to_s }
b.each { |x| "s14" + x.to_s }
b.each { |x| "s15" + x.to_s }
b.each { |x| "s16" + x.to_s }
b.each { |x| "s17" + x.to_s }
b.each { |x| "s18" + x.to_s }
b.each { |x| "s19" + x.to_s }
b.each { |x| "s20" + x.to_s }
b.each { |x| "s21" + x.to_s }
b.each { |x| "s22" + x.to_s }
b.each { |x| "s23" + x.to_s }
b.each { |x| "s24" + x.to_s }
b.each { |x| "s25" + x.to_s }
b.each { |x| "s26" + x.to_s }
b.each { |x| "s27" + x.to_s }
b.each { |x| "s28" + x.to_s }
b.each { |x| "s29" + x.to_s }
b.each { |x| "s30" + x.to_s }
b.each { |x| "s31" + x.to_s }
b.each { |x| "s32" + x.to_s }
b.each { |x| "s33" + x.to_s }
b.each { |x| "s34" + x.to_s }
b.each { |x| "s35" + x.to_s }
b.each { |x| "s36" + x.to_s }
b.each { |x| "s37" + x.to_s }
b.each { |x| "s38" + x.to_s }
b.each { |x| "s39" + x.to_s }
b.each { |x| "s40" + x.to_s }
p b.kept
b.each { |x| nil }
p b.kept
b.each { |x| x + 1 }
p b.kept
last_of(1) { |n| n + 1 }
last_of(2) { |n| n + 2 }
last_of(3) { |n| n + 3 }
last_of(4) { |n| n + 4 }
last_of(5) { |n| n + 5 }
last_of(6) { |n| n + 6 }
last_of(7) { |n| n + 7 }
last_of(8) { |n| n + 8 }
last_of(9) { |n| n + 9 }
last_of(10) { |n| n + 10 }
last_of(11) { |n| n + 11 }
last_of(12) { |n| n + 12 }
last_of(13) { |n| n + 13 }
last_of(14) { |n| n + 14 }
last_of(15) { |n| n + 15 }
last_of(16) { |n| n + 16 }
last_of(17) { |n| n + 17 }
last_of(18) { |n| n + 18 }
last_of(19) { |n| n + 19 }
last_of(20) { |n| n + 20 }
last_of(21) { |n| n + 21 }
last_of(22) { |n| n + 22 }
last_of(23) { |n| n + 23 }
last_of(24) { |n| n + 24 }
last_of(25) { |n| n + 25 }
last_of(26) { |n| n + 26 }
last_of(27) { |n| n + 27 }
last_of(28) { |n| n + 28 }
last_of(29) { |n| n + 29 }
last_of(30) { |n| n + 30 }
last_of(31) { |n| n + 31 }
last_of(32) { |n| n + 32 }
last_of(33) { |n| n + 33 }
last_of(34) { |n| n + 34 }
last_of(35) { |n| n + 35 }
last_of(36) { |n| n + 36 }
last_of(37) { |n| n + 37 }
last_of(38) { |n| n + 38 }
last_of(39) { |n| n + 39 }
last_of(40) { |n| n + 40 }
last_of(41) { |n| n + 41 }
last_of(42) { |n| n + 42 }
last_of(43) { |n| n + 43 }
last_of(44) { |n| n + 44 }
last_of(45) { |n| n + 45 }
last_of(46) { |n| n + 46 }
last_of(47) { |n| n + 47 }
last_of(48) { |n| n + 48 }
last_of(49) { |n| n + 49 }
last_of(50) { |n| n + 50 }
last_of(51) { |n| n + 51 }
last_of(52) { |n| n + 52 }
last_of(53) { |n| n + 53 }
last_of(54) { |n| n + 54 }
last_of(55) { |n| n + 55 }
last_of(56) { |n| n + 56 }
last_of(57) { |n| n + 57 }
last_of(58) { |n| n + 58 }
last_of(59) { |n| n + 59 }
last_of(60) { |n| n + 60 }
last_of(61) { |n| n + 61 }
last_of(62) { |n| n + 62 }
last_of(63) { |n| n + 63 }
last_of(64) { |n| n + 64 }
last_of(65) { |n| n + 65 }
last_of(66) { |n| n + 66 }
last_of(67) { |n| n + 67 }
last_of(68) { |n| n + 68 }
last_of(69) { |n| n + 69 }
last_of(70) { |n| n + 70 }
p last_of(3) { |n| n > 5 ? n : nil }
p last_of(9) { |n| n > 5 ? n : nil }
