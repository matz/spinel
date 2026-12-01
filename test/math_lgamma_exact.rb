# Math.lgamma to the last digit, as the C library's lgamma_r gives it, for
# the arguments whose last digit no two C libraries disagree on. glibc and
# macOS differ in the last digit of lgamma(3.0) and lgamma(0.5), and glibc's
# 32-bit build in that of lgamma(-0.5), so those three are checked to 14
# places.
v, s = Math.lgamma(3.0); p [v.round(14), s]
v, s = Math.lgamma(0.5); p [v.round(14), s]
p Math.log(2.0)
p Math.lgamma(1.0), Math.lgamma(2.0), Math.lgamma(1e-10)
v, s = Math.lgamma(-0.5); p [v.round(14), s]
p Math.lgamma(0.0), Math.lgamma(-0.0), Math.lgamma(Float::INFINITY)
