# Math.lgamma to the last digit, as the C library's lgamma_r gives it (the
# arguments whose last digit no two C libraries disagree on).
p Math.lgamma(3.0)
p Math.lgamma(0.5)
p Math.log(2.0)
p Math.lgamma(1.0), Math.lgamma(2.0), Math.lgamma(1e-10), Math.lgamma(-0.5)
p Math.lgamma(0.0), Math.lgamma(-0.0), Math.lgamma(Float::INFINITY)
