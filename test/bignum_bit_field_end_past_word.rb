# spinel: int64
# Integer#[] on a Bignum raises RangeError where the field's begin plus its
# width does not fit in a signed 64-bit word, as CRuby does, and answers
# where it fits.
M = 9223372036854775807
n = 2**100 + 5
def t(k)
  v = yield
  puts "#{k}: #{v}"
rescue RangeError => e
  puts "#{k}: #{e.class}"
end
t("1..M") { n[1..M] }
t("2..M") { n[2..M] }
t("(M-3)..M") { n[(M - 3)..M] }
t("0...M") { n[0...M] }
t("1...M") { n[1...M] }
t("M..M") { n[M..M] }
t("(M-3)...M") { n[(M - 3)...M] }
t("[1, M]") { n[1, M] }
t("[M, 3]") { n[M, 3] }
t("[M - 3, 4]") { n[M - 3, 4] }
t("[M - 3, 3]") { n[M - 3, 3] }
t("[-1, M]") { n[-1, M] }
b = [n, nil][0]
t("boxed 1..M") { b[1..M] }
t("boxed [M, 3]") { b[M, 3] }
t("boxed M..M") { b[M..M] }
def rg(x, r) = x[r]
def pr(x, a, l) = x[a, l]
t("arg 1..M") { rg(n, 1..M) }
t("arg [1, M]") { pr(n, 1, M) }
t("arg [M - 1, 1]") { pr(n, M - 1, 1) }
t("negative 1..M") { (-n)[1..M] }
t("negative [M, 3]") { (-n)[M, 3] }
# A value in Fixnum range held where a Bignum may be takes CRuby's shift and
# mask, with no such check; 2**62 and -2**62 - 1 are Bignums in CRuby.
x = 2**100
y = x - x + 5
t("small [M, 3]") { y[M, 3] }
t("small (M-1)..M") { y[(M - 1)..M] }
t("negative small [M, 1]") { ((-(2**100 + 5)) >> 100)[M, 1] }
t("2**62 [M, 1]") { (2**63 / 2)[M, 1] }
t("-2**62 [M, 1]") { (-(2**63) / 2)[M, 1] }
t("-2**62 - 1 [M, 1]") { (-(2**63) / 2 - 1)[M, 1] }
def big(f) = f ? 2**80 : 3
t("method small [M, 1]") { big(false)[M, 1] }
t("method big [M, 1]") { big(true)[M, 1] }
