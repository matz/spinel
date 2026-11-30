# bigdecimal/math: BigMath.sqrt, cbrt, hypot, sin, cos, tan, asin, acos,
# atan, atan2, sinh, cosh, tanh, asinh, acosh, atanh, log2, log10, log1p,
# expm1, erf, erfc, gamma, lgamma, frexp, ldexp, PI and E -- bigdecimal
# 4.0.1's lib/bigdecimal/math.rb (Ruby's license or BSD-2-Clause, as the
# gem), ported as power and BigMath.log are in bigdecimal.rb:
#
# - module_function becomes singleton methods (BigMath.sin(x, n); an
#   includer cannot call them bare), private_class_method helpers become
#   __-prefixed ones;
# - Integer#step, Range#bsearch, each_slice and multiple assignment from
#   a helper become loops and single values, so every result stays a
#   BigDecimal type (an Array of BigDecimals answers poly elements, which
#   are narrowed through BigDecimal.__bd);
# - an Integer power that can pass 64 bits ((a - k) ** k in gamma) is a
#   BigDecimal power, and the Float estimates that the gem mixes with
#   BigDecimals are taken as Floats.
require "bigdecimal"

module BigMath
  # The square root of x to prec digits.
  def self.sqrt(x, prec)
    prec = BigDecimal.__validate_prec(prec, "sqrt", false)
    x = BigDecimal.__coerce_math(x, prec)
    x.sqrt(prec)
  end

  # x reduced into [-pi/2, pi/2] (or by pi/2 more), with the sign the sine
  # takes from the number of half turns: [sign, x] as two BigDecimals.
  def self.__sin_reduce(x, prec, add_half_pi)
    return [BigDecimal(1), x] if x >= -Math::PI / 2 && x <= Math::PI / 2 && !add_half_pi
    mod_prec = prec + BigDecimal.double_fig
    pi_extra_prec = (x.exponent > 0 ? x.exponent : 0) + BigDecimal.double_fig
    while true
      pi = PI(mod_prec + pi_extra_prec)
      half_pi = pi / 2
      r = (add_half_pi ? x + pi : x + half_pi).__divmod(pi, false)
      div = BigDecimal.__bd(r[0])
      mod = BigDecimal.__bd(r[1]) - half_pi
      if mod.zero? || mod_prec + mod.exponent <= 0
        mod_prec = mod_prec * 3 / 2 + BigDecimal.double_fig
      elsif mod_prec + mod.exponent < prec
        mod_prec = prec - mod.exponent + BigDecimal.double_fig
      else
        return [(div % 2).zero? ? BigDecimal(1) : BigDecimal(-1), mod.mult(1, prec)]
      end
    end
  end

  def self.cbrt(x, prec)
    prec = BigDecimal.__validate_prec(prec, "cbrt", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return x.infinite? == 1 ? BigDecimal.__inf_result : -BigDecimal.__inf_result if x.infinite?
    return BigDecimal(0) if x.zero?
    neg = x < 0
    x = -x if neg
    ex = x.exponent / 3
    x = x._decimal_shift(-3 * ex)
    y = BigDecimal(Math.cbrt(x.to_f))
    precs = [prec + BigDecimal.double_fig]
    precs << 2 + precs.last / 2 while precs.last > BigDecimal.double_fig
    precs.reverse_each do |p|
      y = (2 * y + x.div(y, p).div(y, p)).div(3, p)
    end
    y._decimal_shift(ex).mult(neg ? -1 : 1, prec)
  end

  def self.hypot(x, y, prec)
    prec = BigDecimal.__validate_prec(prec, "hypot", false)
    x = BigDecimal.__coerce_math(x, prec)
    y = BigDecimal.__coerce_math(y, prec)
    return BigDecimal.__nan_to if x.nan? || y.nan?
    return BigDecimal.__inf_result if x.infinite? || y.infinite?
    prec2 = prec + BigDecimal.double_fig
    sqrt(x.mult(x, prec2) + y.mult(y, prec2), prec)
  end

  def self.sin(x, prec)
    prec = BigDecimal.__validate_prec(prec, "sin", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.infinite? || x.nan?
    n = prec + BigDecimal.double_fig
    one = BigDecimal("1")
    two = BigDecimal("2")
    r = __sin_reduce(x, n, false)
    sign = BigDecimal.__bd(r[0])
    x = BigDecimal.__bd(r[1])
    x1 = x
    x2 = x.mult(x, n)
    y = x
    d = y
    i = one
    z = one
    while !d.zero?
      m = n - (y.exponent - d.exponent).abs
      break if m <= 0
      m = BigDecimal.double_fig if m < BigDecimal.double_fig
      x1 = -x2.mult(x1, n)
      i += two
      z *= (i - one) * i
      d = x1.div(z, m)
      y += d
    end
    y = BigDecimal("1") if y > 1
    y.mult(sign, prec)
  end

  def self.cos(x, prec)
    prec = BigDecimal.__validate_prec(prec, "cos", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.infinite? || x.nan?
    r = __sin_reduce(x, prec + BigDecimal.double_fig, true)
    BigDecimal.__bd(r[0]) * sin(BigDecimal.__bd(r[1]), prec)
  end

  def self.tan(x, prec)
    prec = BigDecimal.__validate_prec(prec, "tan", false)
    sin(x, prec + BigDecimal.double_fig).div(cos(x, prec + BigDecimal.double_fig), prec)
  end

  def self.asin(x, prec)
    prec = BigDecimal.__validate_prec(prec, "asin", false)
    x = BigDecimal.__coerce_math(x, prec)
    raise Math::DomainError, "Out of domain argument for asin" if x < -1 || x > 1
    return BigDecimal.__nan_to if x.nan?
    prec2 = prec + BigDecimal.double_fig
    cos = (1 - x**2).sqrt(prec2)
    if cos.zero?
      PI(prec2).div(x > 0 ? 2 : -2, prec)
    else
      atan(x.div(cos, prec2), prec)
    end
  end

  def self.acos(x, prec)
    prec = BigDecimal.__validate_prec(prec, "acos", false)
    x = BigDecimal.__coerce_math(x, prec)
    raise Math::DomainError, "Out of domain argument for acos" if x < -1 || x > 1
    return BigDecimal.__nan_to if x.nan?
    prec2 = prec + BigDecimal.double_fig
    return (PI(prec2) / 2).sub(asin(x, prec2), prec) if x < 0
    return PI(prec2).div(2, prec) if x.zero?
    sin = (1 - x**2).sqrt(prec2)
    atan(sin.div(x, prec2), prec)
  end

  def self.atan(x, prec)
    prec = BigDecimal.__validate_prec(prec, "atan", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    n = prec + BigDecimal.double_fig
    pi = PI(n)
    neg = x < 0
    x = -x if neg
    return pi.div(neg ? -2 : 2, prec) if x.infinite?
    return pi.div(neg ? -4 : 4, prec) if x.__round_places(n, BigDecimal.__rmode) == 1
    inv = x > 1
    x = BigDecimal("1").div(x, n) if inv
    dbl = x > 0.5
    x = (-1 + sqrt(1 + x.mult(x, n), n)).div(x, n) if dbl
    y = x
    d = y
    t = x
    r = BigDecimal("3")
    x2 = x.mult(x, n)
    while !d.zero?
      m = n - (y.exponent - d.exponent).abs
      break if m <= 0
      m = BigDecimal.double_fig if m < BigDecimal.double_fig
      t = -t.mult(x2, n)
      d = t.div(r, m)
      y += d
      r += 2
    end
    y *= 2 if dbl
    y = pi / 2 - y if inv
    y = -y if neg
    y.mult(1, prec)
  end

  def self.atan2(y, x, prec)
    prec = BigDecimal.__validate_prec(prec, "atan2", false)
    x = BigDecimal.__coerce_math(x, prec)
    y = BigDecimal.__coerce_math(y, prec)
    return BigDecimal.__nan_to if x.nan? || y.nan?
    if x.infinite? || y.infinite?
      one = BigDecimal(1)
      zero = BigDecimal(0)
      x = x.infinite? ? (x > 0 ? one : -one) : zero
      y = y.infinite? ? (y > 0 ? one : -one) : (y.sign < 0 ? -zero : zero)
    end
    if y.zero?
      return BigDecimal(0) if x.sign >= 0
      return y.sign < 0 ? -PI(prec) : PI(prec)
    end
    neg = y < 0
    y = -y if neg
    xlarge = y.abs < x.abs
    prec2 = prec + BigDecimal.double_fig
    if x > 0
      v = xlarge ? atan(y.div(x, prec2), prec) : PI(prec2) / 2 - atan(x.div(y, prec2), prec2)
    else
      v = xlarge ? PI(prec2) - atan(-y.div(x, prec2), prec2) : PI(prec2) / 2 + atan(x.div(-y, prec2), prec2)
    end
    v.mult(neg ? -1 : 1, prec)
  end

  def self.sinh(x, prec)
    prec = BigDecimal.__validate_prec(prec, "sinh", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return x.infinite? == 1 ? BigDecimal.__inf_result : -BigDecimal.__inf_result if x.infinite?
    prec2 = prec + BigDecimal.double_fig
    prec2 -= x.exponent if x.exponent < 0
    e = exp(x, prec2)
    __near_sum(e, BigDecimal(1).div(e, prec2), -1, prec2).div(2, prec)
  end

  # a + ys * b, exactly when the two overlap within d digits of the larger;
  # past that the smaller is one sticky digit below the larger's last
  # digit and d places further, which rounds every way the exact sum does
  # at d digits or fewer. (e and 1/e for a large x are exponents apart:
  # the exact sum of BigDecimal("1e9")'s would be 868 million digits.)
  def self.__near_sum(a, b, ys, d)
    big = a
    small = b
    if a.zero? || b.zero? || !a.finite? || !b.finite?
      return ys > 0 ? a + b : a - b
    end
    flip = b.exponent > a.exponent
    if flip
      big = b
      small = a
    end
    low = big.__exp
    low = big.exponent - d if big.exponent - d < low
    cut = low - 2
    if small.exponent < cut
      small = BigDecimal.new(small.sign < 0 ? -1 : 1, [1], cut - 1)
      a = flip ? small : big
      b = flip ? big : small
    end
    ys > 0 ? a + b : a - b
  end

  def self.cosh(x, prec)
    prec = BigDecimal.__validate_prec(prec, "cosh", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return BigDecimal.__inf_result if x.infinite?
    prec2 = prec + BigDecimal.double_fig
    e = exp(x, prec2)
    __near_sum(e, BigDecimal(1).div(e, prec2), 1, prec2).div(2, prec)
  end

  def self.tanh(x, prec)
    prec = BigDecimal.__validate_prec(prec, "tanh", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return BigDecimal(x.infinite? == 1 ? 1 : -1) if x.infinite?
    prec2 = prec + BigDecimal.double_fig + (x.exponent < 0 ? -x.exponent : 0)
    e = exp(x, prec2)
    einv = BigDecimal(1).div(e, prec2)
    __near_sum(e, einv, -1, prec2).div(__near_sum(e, einv, 1, prec2), prec)
  end

  def self.asinh(x, prec)
    prec = BigDecimal.__validate_prec(prec, "asinh", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return x.infinite? == 1 ? BigDecimal.__inf_result : -BigDecimal.__inf_result if x.infinite?
    return -asinh(-x, prec) if x < 0
    sqrt_prec = prec + (x.exponent < 0 ? -x.exponent : 0) + BigDecimal.double_fig
    log(x + sqrt(x**2 + 1, sqrt_prec), prec)
  end

  def self.acosh(x, prec)
    prec = BigDecimal.__validate_prec(prec, "acosh", false)
    x = BigDecimal.__coerce_math(x, prec)
    raise Math::DomainError, "Out of domain argument for acosh" if x < 1
    return BigDecimal.__inf_result if x.infinite?
    return BigDecimal.__nan_to if x.nan?
    log(x + sqrt(x**2 - 1, prec + BigDecimal.double_fig), prec)
  end

  def self.atanh(x, prec)
    prec = BigDecimal.__validate_prec(prec, "atanh", false)
    x = BigDecimal.__coerce_math(x, prec)
    raise Math::DomainError, "Out of domain argument for atanh" if x < -1 || x > 1
    return BigDecimal.__nan_to if x.nan?
    return BigDecimal.__inf_result if x == 1
    return -BigDecimal.__inf_result if x == -1
    prec2 = prec + BigDecimal.double_fig
    (log(x + 1, prec2) - log(1 - x, prec2)).div(2, prec)
  end

  # log(x) / log(base), rounded half up at prec + 16 digits first, as the
  # gem's log2 and log10 do
  def self.__log_base(x, base, prec)
    return BigDecimal.__nan_to if x.nan?
    return BigDecimal.__inf_result if x.infinite? == 1
    prec2 = prec + BigDecimal.double_fig * 3 / 2
    v = log(x, prec2).div(log(BigDecimal(base), prec2), prec2)
    v = v.__round_places(prec + BigDecimal.double_fig - (v.exponent < 0 ? v.exponent : 0), BigDecimal::ROUND_HALF_UP)
    v.mult(1, prec)
  end

  def self.log2(x, prec)
    prec = BigDecimal.__validate_prec(prec, "log2", false)
    __log_base(BigDecimal.__coerce_math(x, prec), 2, prec)
  end

  def self.log10(x, prec)
    prec = BigDecimal.__validate_prec(prec, "log10", false)
    __log_base(BigDecimal.__coerce_math(x, prec), 10, prec)
  end

  def self.log1p(x, prec)
    prec = BigDecimal.__validate_prec(prec, "log1p", false)
    x = BigDecimal.__coerce_math(x, prec)
    raise Math::DomainError, "Out of domain argument for log1p" if x < -1
    log(x + 1, prec)
  end

  def self.expm1(x, prec)
    prec = BigDecimal.__validate_prec(prec, "expm1", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal(-1) if x.infinite? == -1
    if x < -1
      # lg(e) * x, as the gem's Float * BigDecimal makes it; far enough
      # below -prec, exp(x) is under the precision and the answer is -1
      t = BigDecimal(0.4342944819032518) * x
      return BigDecimal(-1) if t < -(prec + BigDecimal.double_fig)
      exp_prec = prec + t.ceil + BigDecimal.double_fig
    elsif x < 1
      exp_prec = prec - x.exponent + BigDecimal.double_fig
    else
      exp_prec = prec
    end
    return BigDecimal(-1) if exp_prec <= 0
    e = exp(x, exp_prec)
    return e if e.exponent > prec + BigDecimal.double_fig
    e.sub(1, prec)
  end

  def self.erf(x, prec)
    prec = BigDecimal.__validate_prec(prec, "erf", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return BigDecimal(x.infinite? == 1 ? 1 : -1) if x.infinite?
    return BigDecimal(0) if x == 0
    return -erf(-x, prec) if x < 0
    return BigDecimal(1) if x > 5.0e9 # erf(5000000000) > 1 - 1e-10000000000000000000
    return BigDecimal(1) if __exp_square_overflows(x)
    if x > 8
      xf = x.to_f
      log10_erfc = -(xf * xf) / Math.log(10) - Math.log10(xf * Math::PI**0.5)
      erfc_prec = prec + log10_erfc.ceil
      erfc_prec = 1 if erfc_prec < 1
      erfc = __erfc_asymptotic(x, erfc_prec)
      unless erfc.nan?
        return BigDecimal(1) if erfc.exponent < -prec - BigDecimal.double_fig
        return BigDecimal(1).sub(erfc, prec)
      end
    end
    prec2 = prec + BigDecimal.double_fig
    x_smallprec = x.mult(1, Integer.sqrt(prec2) / 2)
    erf1 = __erf_taylor(x_smallprec, BigDecimal(0), BigDecimal(0), prec2)
    __erf_taylor(x - x_smallprec, x_smallprec, erf1, prec2).mult(1, prec)
  end

  def self.erfc(x, prec)
    prec = BigDecimal.__validate_prec(prec, "erfc", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return BigDecimal(x.infinite? == 1 ? 0 : 2) if x.infinite?
    return BigDecimal(1).sub(erf(x, prec + BigDecimal.double_fig), prec) if x < 0
    return BigDecimal(0) if x > 5.0e9 # erfc(5000000000) < 1e-10000000000000000000 (underflow)
    return BigDecimal(0) if __exp_square_overflows(x)
    if x >= 8
      y = __erfc_asymptotic(x, prec)
      return y.mult(1, prec) unless y.nan?
    end
    log10 = 2.302585092994046
    c = x.ceil
    high_prec = prec + BigDecimal.double_fig + (c * c / log10).ceil
    BigDecimal(1).sub(erf(x, high_prec), prec)
  end

  # Does e ** (x * x) have an exponent past the Integer range? Then erfc(x)
  # underflows (CRuby answers 0.0 at 4.8e9) and the asymptotic series
  # could not compute it.
  def self.__exp_square_overflows(x)
    xf = x.to_f
    xf * xf * 0.4342944819032518 > BigDecimal::EXP_MAX.to_f
  end

  # erf(a + x) from erf(a) by its Taylor series around a
  def self.__erf_taylor(x, a, erf_a, prec)
    return erf_a if x.zero?
    scale = BigDecimal(2).div(sqrt(PI(prec), prec), prec)
    c_prev = erf_a.div(scale.mult(exp(-a * a, prec), prec), prec)
    c_next = (2 * a * c_prev).add(1, prec).mult(x, prec)
    sum = c_prev.add(c_next, prec)
    k = 2
    while true
      cn = (c_prev.mult(x, prec) + a * c_next).mult(2, prec).mult(x, prec).div(k, prec)
      sum = sum.add(cn, prec)
      c_prev = c_next
      c_next = cn
      done_prev = c_prev.zero? || c_prev.exponent < sum.exponent - prec
      done_next = c_next.zero? || c_next.exponent < sum.exponent - prec
      break if done_prev && done_next
      k += 1
    end
    value = sum.mult(scale.mult(exp(-(x + a).mult(x + a, prec), prec), prec), prec)
    value > 1 ? BigDecimal(1) : value
  end

  # erfc(x) by its asymptotic series, or NaN where the gem answers nil
  # (no term count reaches prec)
  def self.__erfc_asymptotic(x, prec)
    prec += BigDecimal.double_fig
    xf = x.to_f
    # Range#bsearch: the least k in 1..xf**2 where the term is small enough
    lo = 1
    sq = xf * xf
    # capped where (lo + hi) still fits an Integer: 2 ** 60 on a 64-bit
    # build, 2 ** 28 on a 32-bit one (no term count past it is ever asked)
    cap = 1 << (0.size * 8 - 4)
    hi = sq > cap.to_f ? cap : sq.floor
    kmax = 0
    while lo <= hi
      k = (lo + hi) / 2
      if Math.log(2) / 2 + k * Math.log(k) - k - 2 * k * Math.log(xf) < -prec * Math.log(10)
        kmax = k
        hi = k - 1
      else
        lo = k + 1
      end
    end
    return BigDecimal::NAN if kmax == 0
    sum = BigDecimal(1)
    x2 = x.mult(x, prec)
    d = BigDecimal(1)
    k = 1
    while k <= kmax
      d = d.div(x2, prec).mult(1 - 2 * k, prec).div(2, prec)
      sum = sum.add(d, prec)
      k += 1
    end
    sum.div(exp(x2, prec).mult(PI(prec).sqrt(prec), prec), prec).div(x, prec)
  end

  def self.gamma(x, prec)
    prec = BigDecimal.__validate_prec(prec, "gamma", false)
    x = BigDecimal.__coerce_math(x, prec)
    prec2 = prec + BigDecimal.double_fig
    if x < 0.5
      raise Math::DomainError, "Numerical argument is out of domain - gamma" if x.frac.zero?
      pi = PI(prec2)
      sin = __sinpix(x, pi, prec2)
      return pi.div(gamma(1 - x, prec2).mult(sin, prec2), prec)
    elsif x.frac.zero? && x < 1000 * prec
      return __gamma_positive_integer(x, prec2).mult(1, prec)
    end
    a = __spouge_a(prec2)
    sum = __spouge_sum(x, prec2, a)
    (x + (a - 1)).power(x - 0.5, prec2).mult(BigMath.exp(1 - x, prec2), prec2).mult(sum, prec)
  end

  # [log |gamma(x)|, sign of gamma(x)]
  def self.lgamma(x, prec)
    prec = BigDecimal.__validate_prec(prec, "lgamma", false)
    x = BigDecimal.__coerce_math(x, prec)
    r = __lgamma(x, prec)
    [r, __lgamma_sign(x, prec)]
  end

  # the sign lgamma answers: -1 only where sin(pi * x) is negative below 1/2
  def self.__lgamma_sign(x, prec)
    return 1 unless x < 0.5
    return 1 if x.frac.zero?
    prec2 = prec + BigDecimal.double_fig
    __sinpix(x, PI(prec2), prec2) > 0 ? 1 : -1
  end

  def self.__lgamma(x, prec)
    prec2 = prec + BigDecimal.double_fig
    if x < 0.5
      return BigDecimal::INFINITY if x.frac.zero?
      while true
        pi = PI(prec2)
        sin = __sinpix(x, pi, prec2)
        log_gamma = BigMath.log(pi, prec2).sub(__lgamma(1 - x, prec2) + BigMath.log(sin.abs, prec2), prec)
        return log_gamma if prec2 + log_gamma.exponent > prec + BigDecimal.double_fig
        prec2 = prec2 * 3 / 2
      end
    elsif x.frac.zero? && x < 1000 * prec
      BigMath.log(__gamma_positive_integer(x, prec2), prec)
    else
      diff1_exponent = (x - 1).exponent
      diff2_exponent = (x - 2).exponent
      extremely_near_one = diff1_exponent < -prec2
      extremely_near_two = diff2_exponent < -prec2
      if extremely_near_one || extremely_near_two
        base = extremely_near_one ? 1 : 2
        d = BigDecimal(1)._decimal_shift(1 - prec2)
        log_gamma_d = __lgamma(base + d, prec2)
        return log_gamma_d.mult(x - base, prec2).div(d, prec)
      end
      extra = -diff1_exponent > -diff2_exponent ? -diff1_exponent : -diff2_exponent
      prec2 += extra if extra > 0
      a = __spouge_a(prec2)
      sum = __spouge_sum(x, prec2, a)
      BigMath.log(sum, prec2).add((x - 0.5).mult(BigMath.log(x.add(a - 1, prec2), prec2), prec2) + 1 - x, prec)
    end
  end

  # Spouge's approximation: its parameter a, and its sum (the gem's
  # _gamma_spouge_sum_part answers both)
  def self.__spouge_a(prec) = (prec / Math.log10(2 * Math::PI)).ceil

  # log10 of a positive finite BigDecimal as a Float, past Float's range
  def self.__log10_f(v)
    e = v.exponent
    Math.log10(v._decimal_shift(-e).to_f) + e
  end

  def self.__spouge_sum(x, prec, a)
    x -= 1
    low_prec = 16
    log10f = Math.log(10)
    x_low_prec = x.mult(1, low_prec)
    loggamma_k = 0.0
    ck_max = nil
    k = 1
    while k <= a - 1
      loggamma_k += Math.log10(k - 1) if k > 1
      ck = -loggamma_k - k / log10f + (k - 0.5) * Math.log10(a - k) - __log10_f(x_low_prec.add(k, low_prec))
      ck_max = ck if ck_max.nil? || ck > ck_max
      k += 1
    end
    if x < 1
      approx_sum_exponent = -Math.log10(a) / 2
    else
      ratio = (x_low_prec / x_low_prec.add(a, low_prec)).to_f
      approx_sum_exponent = Math.log10(2 * Math::PI) / 2 + x_low_prec.add(0.5, low_prec).to_f * Math.log10(ratio)
    end
    extra = ck_max.ceil - approx_sum_exponent.floor
    prec2 = (extra > 0 ? extra : 0) + prec
    einv = BigMath.exp(-1, prec2)
    sum = (PI(prec) * 2).sqrt(prec).mult(BigMath.exp(-a, prec), prec)
    y = BigDecimal(1)
    k = 1
    while k <= a - 1
      y = y.div(1 - k, prec2) if k > 1
      y = y.mult(einv, prec2)
      # (a - k)**k / sqrt(a - k) as (a - k)**(k - 1) * sqrt(a - k): the divisor
      # is then x + k, a few digits, which divides without a long division
      z = y.mult(BigDecimal(a - k)**(k - 1), prec2).mult(BigDecimal(a - k).sqrt(prec2), prec2).div(x.add(k, prec2), prec2)
      sum = sum.add(z, prec2)
      k += 1
    end
    sum
  end

  # (x - 1)!, multiplying pairs so the operands stay balanced
  def self.__gamma_positive_integer(x, prec)
    return x if x == 1
    numbers = []
    i = 1
    n = x.to_i
    while i < n
      numbers << BigDecimal(i)
      i += 1
    end
    while numbers.size > 1
      paired = []
      j = 0
      while j < numbers.size
        a = BigDecimal.__bd(numbers[j])
        paired << (j + 1 < numbers.size ? a.mult(BigDecimal.__bd(numbers[j + 1]), prec) : a)
        j += 2
      end
      numbers = paired
    end
    BigDecimal.__bd(numbers.first)
  end

  # sin(pi * x), reduced to (0, 1/2] first
  def self.__sinpix(x, pi, prec)
    x = x % 2
    sign = x > 1 ? -1 : 1
    x %= 1
    x = 1 - x if x > 0.5 # to avoid sin(pi*x) loss of precision for x close to 1
    sign * sin(x.mult(pi, prec), prec)
  end

  # [x / 10**e, e] with the mantissa in [0.1, 1)
  def self.frexp(x)
    x = BigDecimal.__coerce_math(x, 0)
    return [x, 0] unless x.finite?
    exponent = x.exponent
    [x._decimal_shift(-exponent), exponent]
  end

  def self.ldexp(x, exponent)
    x = BigDecimal.__coerce_math(x, 0)
    e = BigDecimal.__precision(exponent)
    x.finite? ? x._decimal_shift(e) : x
  end

  # pi to prec digits, by Machin's formula
  def self.PI(prec)
    prec = BigDecimal.__validate_prec(prec, "PI", false)
    # (gamma, lgamma and sin ask for the same precisions over and over; the
    # series below rounds through * and +, which follow the limit and the
    # rounding mode, so only the default modes' answers are kept)
    memo = BigDecimal::MODES[1] == BigDecimal::ROUND_HALF_UP && BigDecimal::MODES[2] == 0
    return PI_MEMO[prec] if memo && PI_MEMO.key?(prec)
    pi = __pi(prec)
    PI_MEMO[prec] = pi if memo
    pi
  end

  PI_MEMO = {}

  def self.__pi(prec)
    n = prec + BigDecimal.double_fig
    zero = BigDecimal("0")
    one = BigDecimal("1")
    two = BigDecimal("2")
    m25 = BigDecimal("-0.04")
    m57121 = BigDecimal("-57121")
    pi = zero
    d = one
    k = one
    t = BigDecimal("-80")
    while !d.zero?
      m = n - (pi.exponent - d.exponent).abs
      break if m <= 0
      m = BigDecimal.double_fig if m < BigDecimal.double_fig
      t = t * m25
      d = t.div(k, m)
      k = k + two
      pi = pi + d
    end
    d = one
    k = one
    t = BigDecimal("956")
    while !d.zero?
      m = n - (pi.exponent - d.exponent).abs
      break if m <= 0
      m = BigDecimal.double_fig if m < BigDecimal.double_fig
      t = t.div(m57121, n)
      d = t.div(k, m)
      pi = pi + d
      k = k + two
    end
    pi.mult(1, prec)
  end

  # e to prec digits
  def self.E(prec)
    prec = BigDecimal.__validate_prec(prec, "E", false)
    exp(1, prec)
  end
end
