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
