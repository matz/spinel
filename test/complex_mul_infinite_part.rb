# Complex#* with an infinite part times a zero part answers that zero, not
# NaN, as CRuby's safe_mul does.
inf = Float::INFINITY
p Complex(inf, 0) * Complex(1, 0)
p Complex(inf, 0) * Complex(0, 1)
p Complex(0, inf) * Complex(1, 0)
p Complex(-inf, 0.0) * Complex(0.0, 2)
p Complex(Float::NAN, 0) * Complex(1, 0)
p Complex(1, 2) * Complex(3, 4)
p Complex(1.5, 0) * Complex(0, 2)
