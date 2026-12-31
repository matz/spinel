# A minimal BigDecimal for Spinel (#4881): an exact decimal, in pure Ruby.
#
# The value is sign * mantissa * 10 ** exponent, the mantissa an array of
# decimal digits (least significant first). Digits rather than one Integer:
# a mantissa outgrows a 64-bit Integer at 19 digits, and Spinel's Integer
# only grows past that under --int-overflow=promote; this works in every mode.
#
# Covered: BigDecimal(Integer), BigDecimal(String) (decimal and exponent
# forms, "NaN", "Infinity", "+Infinity", "-Infinity", and a signed zero),
# BigDecimal(Float) with no precision, + - * / with a BigDecimal, Integer
# or Float on either side, comparison (<=>, ==, <, <=, >, >=, clamp through
# Comparable), -@, abs, zero?, nonzero?, negative?, positive?, nan?,
# infinite?, finite?, sign (the SIGN_* constants), BigDecimal::NAN and
# BigDecimal::INFINITY, exponent, precision, scale, precision_scale,
# n_significant_digits, split, fix, frac, hash and eql? (so a BigDecimal
# is a Hash key, 1.0 and 1 the same one), to_f, to_i / to_int, to_r,
# to_s / inspect in CRuby's "0.xxxen" form and to_s(fmt) with its formats
# ("F", "+", " ", digit grouping such as "3F", or an Integer), Math.sqrt
# through to_f (a Float, as in CRuby), the seven rounding constants
# (ROUND_UP, ROUND_DOWN, ROUND_HALF_UP, ROUND_HALF_DOWN, ROUND_HALF_EVEN,
# ROUND_CEILING, ROUND_FLOOR, with CRuby's integer values) and #round(n) /
# #round(n, mode) for a constant or its Symbol, and #floor, #ceil and
# #truncate with or without n. Every mode is computed on the digit array,
# so it is exact and never goes through a Float.
#
# Division carries as many significant digits as CRuby's: the larger
# operand's precision plus 16, and at least 32, rounded half up (CRuby's
# default mode) from the exact quotient. div(v, n), quo(v, n), add(v, n),
# sub(v, n) and mult(v, n) round to n significant digits instead (n = 0:
# as the operator does); div(v) is the floored quotient as an Integer, and
# %, modulo, remainder and divmod are exact, with CRuby's signs.
#
# NaN, the two infinities and -0 follow CRuby's default exception mode, in
# which none of them raises: 1 / 0 is Infinity, 0 / 0 and Infinity -
# Infinity are NaN, NaN compares unequal to everything (<=> answers nil, the
# relational operators false), and a negative result that rounds or
# underflows to zero is -0.0. Converting a NaN or an infinity to an Integer
# (to_i, round, floor, ceil and truncate with no digits) raises
# FloatDomainError, as in CRuby.
#
# ** and power (exact for an Integer exponent), sqrt(n), BigMath.log and
# BigMath.exp are bigdecimal 4.0.1's own Ruby, ported (see "powers and
# roots" below).
#
# BigDecimal.mode sets the exception flags (EXCEPTION_NaN, _INFINITY,
# _ZERODIVIDE: FloatDomainError where CRuby raises it, with its messages)
# and the rounding mode that round, / and the digit-taking methods use;
# BigDecimal.limit caps the digits of + - * / results; save_rounding_mode,
# save_exception_mode and save_limit restore them after a block; round
# takes half:. CRuby keeps these per thread, this package once per program.
class BigDecimal < Numeric
  include Comparable

  # CRuby's BigDecimal::ROUND_* values, and the internal names its Symbols
  # map to (the same numbers). #round takes either.
  ROUND_UP = 1
  ROUND_DOWN = 2
  ROUND_HALF_UP = 3
  ROUND_HALF_DOWN = 4
  ROUND_CEILING = 5
  ROUND_FLOOR = 6
  ROUND_HALF_EVEN = 7

  # BigDecimal.mode's exception flags (EXCEPTION_OVERFLOW is INFINITY's
  # bit, as in CRuby) and its ROUND_MODE selector.
  EXCEPTION_INFINITY = 1
  EXCEPTION_NaN = 2
  EXCEPTION_UNDERFLOW = 4
  EXCEPTION_OVERFLOW = 1
  EXCEPTION_ZERODIVIDE = 16
  EXCEPTION_ALL = 255
  ROUND_MODE = 256
  BASE = 1_000_000_000
  VERSION = "4.0.1"

  # The global modes: [exception flags, rounding mode, limit]. CRuby keeps
  # them per thread; here there is one set for the program.
  MODES = [0, 3, 0]

  # CRuby's BigDecimal#sign values.
  SIGN_NaN = 0
  SIGN_POSITIVE_ZERO = 1
  SIGN_NEGATIVE_ZERO = -1
  SIGN_POSITIVE_FINITE = 2
  SIGN_NEGATIVE_FINITE = -2
  SIGN_POSITIVE_INFINITE = 3
  SIGN_NEGATIVE_INFINITE = -3

  # sign: -1, 0 or 1; digits: least significant first, stored with no
  # leading or trailing zero. A zero is [] with sign 0, and remembers a
  # negative sign given with no nonzero digit as CRuby's -0 (@__sp_negz).
  # kind: 0 for a finite value, 1 for NaN (sign 0), 2 for an infinity of
  # the given sign; neither has digits.
  def initialize(sign, digits, exp, kind = 0)
    @__sp_kind = kind
    @__sp_negz = false
    if kind != 0
      @__sp_sign = kind == 2 ? sign : 0
      @__sp_digits = BigDecimal.__no_digits
      @__sp_exp = 0
    else
      lo = 0
      lo += 1 while lo < digits.length && digits[lo] == 0
      hi = digits.length
      hi -= 1 while hi > lo && digits[hi - 1] == 0
      if lo >= hi
        @__sp_sign = 0
        @__sp_digits = BigDecimal.__no_digits
        @__sp_exp = 0
        @__sp_negz = sign < 0
      else
        @__sp_sign = sign.to_i
        # copied into a fresh Array of Integers, and the exponent made an
        # Integer: the arguments are typed by every caller, and the fields
        # stay one type only if they are rebuilt here
        d = Array.new(hi - lo, 0)
        j = lo
        while j < hi
          d[j - lo] = digits[j].to_i
          j += 1
        end
        @__sp_digits = d
        @__sp_exp = (exp + lo).to_i
      end
    end
  end

  def __sign = @__sp_sign
  def __digits = @__sp_digits
  def __exp = @__sp_exp
  def __kind = @__sp_kind

  # -1 for a value with the sign bit set (-0 and -Infinity included), 1
  # otherwise: the sign a product or quotient takes from this operand.
  def __signbit = @__sp_sign < 0 || @__sp_negz ? -1 : 1

  def self.__nan = BigDecimal.new(0, __no_digits, 0, 1)
  def self.__inf(sign) = BigDecimal.new(sign, __no_digits, 0, 2)
  def self.__zero(sign) = BigDecimal.new(sign, __no_digits, 0)

  # ---- modes ----

  # mode(EXCEPTION_*) reads those exception flags, mode(EXCEPTION_*, flag)
  # sets or clears them and answers all of them; mode(ROUND_MODE) reads
  # the rounding mode, mode(ROUND_MODE, mode) sets it (a ROUND_* Integer or
  # its Symbol) and answers it. nil as the second argument only reads.
  def self.mode(which, *args)
    raise ArgumentError, "wrong number of arguments (given #{args.length + 1}, expected 1..2)" if args.length > 1
    w = __precision(which)
    v = args.length == 1 ? args[0] : nil
    # (as bigdecimal.c: any selector meeting EXCEPTION_ALL reads or writes
    # the exception flags, even one with no writable bit, such as 8; a read
    # answers every flag, not just the selected ones)
    if w & EXCEPTION_ALL == 0
      raise TypeError, "first argument for BigDecimal.mode invalid" unless w == ROUND_MODE
      MODES[1] = __round_mode(v) unless nil.equal?(v)
      return MODES[1]
    end
    return MODES[0] if nil.equal?(v)
    raise ArgumentError, "second argument must be true or false" unless true.equal?(v) || false.equal?(v)
    bits = w & (EXCEPTION_INFINITY | EXCEPTION_NaN | EXCEPTION_UNDERFLOW | EXCEPTION_ZERODIVIDE)
    MODES[0] = v ? (MODES[0] | bits) : (MODES[0] & ~bits)
    MODES[0]
  end

  # limit answers the significant-digit limit (0: none) on the results of
  # + - * /; limit(n) sets it and answers the old one.
  def self.limit(*args)
    raise ArgumentError, "wrong number of arguments (given #{args.length}, expected 0..1)" if args.length > 1
    old = MODES[2]
    if args.length == 1 && !args[0].nil?
      n = __precision(args[0])
      raise ArgumentError, "argument must be positive" if n < 0
      MODES[2] = n
    end
    old
  end

  # The block's value, with the rounding mode, the exception flags or the
  # limit put back afterwards, whatever the block did to it.
  def self.save_rounding_mode
    saved = MODES[1]
    begin
      yield
    ensure
      MODES[1] = saved
    end
  end

  def self.save_exception_mode
    saved = MODES[0]
    begin
      yield
    ensure
      MODES[0] = saved
    end
  end

  def self.save_limit
    saved = MODES[2]
    begin
      yield
    ensure
      MODES[2] = saved
    end
  end

  def self.__rmode = MODES[1]

  # x, raising FloatDomainError when it is NaN or an infinity and that
  # exception is on. CRuby says "results in" when it checks a value an
  # operation answers (CheckGetValue) and "results to" when an operation
  # meets a special value inside (VpException); `to` picks the latter.
  def self.__chk(v, to)
    x = __bd(v)
    return x if x.__kind == 0
    w = to ? "to" : "in"
    if x.__kind == 1
      raise FloatDomainError, (to ? "Computation results to 'NaN'" : "Computation results in 'NaN' (Not a Number)") if MODES[0] & EXCEPTION_NaN != 0
    elsif MODES[0] & EXCEPTION_INFINITY != 0
      raise FloatDomainError, "Computation results #{w} '#{x.__sign > 0 ? "" : "-"}Infinity'"
    end
    x
  end

  # v as a BigDecimal-typed value. Spinel types a returned parameter by
  # what its callers pass, and an element of an Array of BigDecimals (the
  # pair __divmod answers) is a poly value; narrowing through is_a? gives
  # every caller of __chk a BigDecimal back.
  def self.__bd(v)
    return v if v.is_a?(BigDecimal)
    raise TypeError, "#{v.class} is not a BigDecimal"
  end

  # NaN or a signed infinity made inside an operation
  def self.__nan_to = __chk(__nan, true)
  def self.__inf_to(sign) = __chk(__inf(sign), true)

  # This value rounded to the limit, when there is one.
  def __limited
    l = MODES[2]
    l == 0 ? self : __round_sig(l)
  end

  # ---- magnitudes: arrays of decimal digits, least significant first ----

  def self.__cmp_mag(a, b)
    return a.length <=> b.length if a.length != b.length
    i = a.length - 1
    while i >= 0
      return a[i] <=> b[i] if a[i] != b[i]
      i -= 1
    end
    0
  end

  # (Every digit array is made with Array.new(n, 0): Spinel types that an
  # Array of Integers, where [] grown by << is a poly Array whose every
  # read and write is a run-time dispatch -- most of the package's time.)
  def self.__no_digits = Array.new(0, 0)

  # a[start, len] as an Array of Integers (a slice may be nil, which would
  # make its type nilable)
  def self.__slice(a, start, len)
    r = Array.new(len, 0)
    i = 0
    while i < len
      r[i] = a[start + i]
      i += 1
    end
    r
  end

  def self.__add_mag(a, b)
    n = a.length > b.length ? a.length : b.length
    r = Array.new(n + 1, 0)
    carry = 0
    i = 0
    while i < n
      s = (i < a.length ? a[i] : 0) + (i < b.length ? b[i] : 0) + carry
      if s >= 10
        r[i] = s - 10
        carry = 1
      else
        r[i] = s
        carry = 0
      end
      i += 1
    end
    if carry > 0
      r[n] = carry
    else
      r.pop
    end
    r
  end

  # a - b for a >= b
  def self.__sub_mag(a, b)
    r = Array.new(a.length, 0)
    borrow = 0
    i = 0
    while i < a.length
      d = a[i] - (i < b.length ? b[i] : 0) - borrow
      if d < 0
        d += 10
        borrow = 1
      else
        borrow = 0
      end
      r[i] = d
      i += 1
    end
    r.pop while r.length > 0 && r[r.length - 1] == 0
    r
  end

  # Column sums first, the carries once at the end: a column holds at most
  # 81 per digit pair, so it stays an Integer for any length a 32-bit
  # target can hold, and each digit pair is one multiply-add.
  def self.__mul_mag(a, b)
    return __no_digits if a.empty? || b.empty?
    r = Array.new(a.length + b.length, 0)
    bn = b.length
    i = 0
    while i < a.length
      ai = a[i]
      if ai != 0
        j = 0
        while j < bn
          r[i + j] += ai * b[j]
          j += 1
        end
      end
      i += 1
    end
    carry = 0
    k = 0
    while k < r.length
      t = r[k] + carry
      r[k] = t % 10
      carry = t / 10
      k += 1
    end
    r.pop while r.length > 0 && r[r.length - 1] == 0
    r
  end

  # a times 10 ** k
  def self.__shift_mag(a, k)
    return a if a.empty? || k <= 0
    Array.new(k, 0) + a
  end

  # The quotient of a / b (b nonzero), by long division; the remainder
  # replaces the contents of rem (an out parameter, so both stay Arrays of
  # Integers rather than a poly pair). A divisor of up to DIV_PACK digits
  # divides in an Integer; a longer one estimates each quotient digit from
  # its leading DIV_LEAD digits and corrects it, one multiply-subtract per digit.
  # How many decimal digits division packs into one Integer: every
  # intermediate (a remainder times 10 plus a digit, a quotient digit times
  # the divisor) stays below 10 ** (PACK + 1), which is within an Integer
  # that is 64 bits (17) or, on a 32-bit target without promotion, 32 (8).
  DIV_PACK = 0.size >= 8 ? 17 : 8
  # The leading digits a quotient digit is estimated from, the divisor's
  # (the remainder's window is one longer); the corrections below make up
  # for an estimate off by one either way.
  DIV_LEAD = DIV_PACK - 1

  def self.__divmod_mag(a, b, rem)
    n = b.length
    q = Array.new(a.length, 0)
    rem.clear
    if n <= DIV_PACK
      bint = 0
      j = n - 1
      while j >= 0
        bint = bint * 10 + b[j]
        j -= 1
      end
      r = 0
      i = a.length - 1
      while i >= 0
        r = r * 10 + a[i]
        d = r / bint
        q[i] = d
        r -= d * bint
        i -= 1
      end
      while r > 0
        rem << r % 10
        r /= 10
      end
    else
      # The running remainder lives in place: digit i's window is
      # w[i, n + 1], below 10 * b, with nothing above it (the dividend
      # padded with zeros), so no step shifts it.
      w = Array.new(a.length + n + 1, 0)
      j = 0
      while j < a.length
        w[j] = a[j]
        j += 1
      end
      blead = 0
      j = n - 1
      while j >= n - DIV_LEAD
        blead = blead * 10 + b[j]
        j -= 1
      end
      i = a.length - 1
      while i >= 0
        wlead = 0
        j = i + n
        while j >= i + n - DIV_LEAD
          wlead = wlead * 10 + w[j]
          j -= 1
        end
        d = wlead / blead
        d = 9 if d > 9
        if d > 0
          # w -= d * b; a borrow out of the top means d was one too many
          borrow = 0
          j = 0
          while j <= n
            t = w[i + j] - (j < n ? b[j] * d : 0) - borrow
            if t < 0
              borrow = (9 - t) / 10
              t += borrow * 10
            else
              borrow = 0
            end
            w[i + j] = t
            j += 1
          end
          while borrow > 0
            d -= 1
            carry = 0
            j = 0
            while j <= n
              t = w[i + j] + (j < n ? b[j] : 0) + carry
              if t >= 10
                w[i + j] = t - 10
                carry = 1
              else
                w[i + j] = t
                carry = 0
              end
              j += 1
            end
            borrow -= carry
          end
        end
        # one too few: the window is still at least b
        while __cmp_window_at(w, i, b) >= 0
          borrow = 0
          j = 0
          while j <= n
            t = w[i + j] - (j < n ? b[j] : 0) - borrow
            if t < 0
              w[i + j] = t + 10
              borrow = 1
            else
              w[i + j] = t
              borrow = 0
            end
            j += 1
          end
          d += 1
        end
        q[i] = d
        i -= 1
      end
      top = n
      top -= 1 while top >= 0 && w[top] == 0
      j = 0
      while j <= top
        rem << w[j]
        j += 1
      end
    end
    q.pop while q.length > 0 && q[q.length - 1] == 0
    q
  end

  # w[i, n + 1] (leading zeros allowed) <=> b (n digits)
  def self.__cmp_window_at(w, i, b)
    n = b.length
    return 1 if w[i + n] != 0
    j = n - 1
    while j >= 0
      return w[i + j] <=> b[j] if w[i + j] != b[j]
      j -= 1
    end
    0
  end

  # ---- conversion ----

  def self.__from(v)
    return v if v.is_a?(BigDecimal)
    return __parse(v.to_s) if v.is_a?(Integer)
    return __chk(__from_float(v, 0), false) if v.is_a?(Float)
    raise TypeError, "#{v.class} can't be coerced into BigDecimal"
  end

  # CRuby's rb_float_convert_to_BigDecimal: digs 0 is the shortest decimal
  # (Float#to_s), kept to 16 significant digits (BIGDECIMAL_DOUBLE_FIGURES)
  # by truncation, as CRuby keeps them; digs 1..16 is the Float rounded to
  # that many digits (dtoa mode 2: correctly rounded, ties to even, which
  # is what printf's %e does); more is "precision too large.".
  def self.__from_float(f, digs)
    return __nan if f.nan?
    return __inf(f > 0 ? 1 : -1) if f.infinite?
    return __zero(1.0 / f < 0 ? -1 : 1) if f == 0.0
    raise ArgumentError, "precision too large." if digs > double_fig
    b = __parse(digs == 0 ? f.to_s : format("%.#{digs - 1}e", f))
    b.__truncate_digits(double_fig)
  end

  # This value with only its first n significant digits (finite values;
  # the rest are dropped, not rounded).
  def __truncate_digits(n)
    return self if @__sp_kind != 0 || @__sp_digits.length <= n
    drop = @__sp_digits.length - n
    BigDecimal.new(@__sp_sign, BigDecimal.__slice(@__sp_digits, drop, n), @__sp_exp + drop)
  end

  # BigDecimal(String): CRuby's strict parse (VpAlloc), an ArgumentError
  # for anything else.
  def self.__parse(s)
    b = __scan(s, true)
    raise ArgumentError, "invalid value for BigDecimal(): \"#{s}\"" if b.nil?
    b
  end

  # String#to_d: the longest number at the start of s, 0.0 for none.
  def self.interpret_loosely(s)
    b = __scan(s, false)
    b.nil? ? __zero(1) : __chk(b, false)
  end

  def self.__space?(c) = c == 32 || (c >= 9 && c <= 13)
  def self.__digit?(c) = c >= 48 && c <= 57

  # A port of CRuby's VpAlloc. Leading blanks, then "Infinity",
  # "+Infinity", "-Infinity" or "NaN" followed only by blanks; or an
  # optional "#", a sign, integer digits, "." and fraction digits, and an
  # exponent after e, E, d or D. An underscore may stand between two digits
  # (and end the integer part). Strict, blanks may only trail, anything
  # else is nil, and so is a number with no digits or an exponent with
  # none. Not strict, a blank or anything unexpected ends the number, and
  # nothing valid at the start is nil.
  def self.__scan(s, strict)
    raise ArgumentError, "string contains null byte" if s.include?("\0")
    n = s.bytesize
    j = 0
    j += 1 while j < n && __space?(s.getbyte(j))
    rest = s.byteslice(j, n - j)
    ["Infinity", "+Infinity", "-Infinity", "NaN"].each do |w|
      next unless rest.start_with?(w)
      k = w.length
      k += 1 while k < rest.bytesize && __space?(rest.getbyte(k))
      next if k < rest.bytesize
      return __nan if w == "NaN"
      return __inf(w == "-Infinity" ? -1 : 1)
    end
    j += 1 if j < n && s.getbyte(j) == 35
    sign = 1
    if j < n && (s.getbyte(j) == 45 || s.getbyte(j) == 43)
      sign = -1 if s.getbyte(j) == 45
      j += 1
    end
    digits = Array.new(0, 0)
    ni = 0
    nf = 0
    ne = 0
    eval_exp = 0
    eovf = false
    # (a local: EXP_MAX read inside the digit loop stalls Spinel's analysis)
    ecap = (EXP_MAX - 9) / 10
    esign = 1
    exp_seen = false
    done = false
    # the integer part
    while true
      if j >= n
        done = true
        break
      end
      c = s.getbyte(j)
      if !strict && __space?(c)
        done = true
        break
      end
      if c == 95
        return nil if ni == 0
        nx = j + 1 < n ? s.getbyte(j + 1) : 0
        if nx == 0 || __space?(nx) || __digit?(nx)
          j += 1
          next
        end
        return nil if strict
        done = true
        break
      end
      break unless __digit?(c)
      digits << c.to_i - 48
      ni += 1
      j += 1
    end
    # the fraction
    if !done && s.getbyte(j) == 46
      j += 1
      while true
        if j >= n
          done = true
          break
        end
        c = s.getbyte(j)
        if !strict && __space?(c)
          done = true
          break
        end
        if c == 95
          if nf > 0 && j + 1 < n && __digit?(s.getbyte(j + 1))
            j += 1
            next
          end
          return nil if strict
          done = true
          break
        end
        break unless __digit?(c)
        digits << c.to_i - 48
        nf += 1
        j += 1
      end
    end
    # the exponent
    if !done
      c = s.getbyte(j)
      if c == 101 || c == 69 || c == 100 || c == 68
        exp_seen = true
        j += 1
        if j < n && (s.getbyte(j) == 45 || s.getbyte(j) == 43)
          esign = -1 if s.getbyte(j) == 45
          j += 1
        end
        while true
          if j >= n
            done = true
            break
          end
          c = s.getbyte(j)
          if !strict && __space?(c)
            done = true
            break
          end
          if c == 95
            if ne > 0 && j + 1 < n && __digit?(s.getbyte(j + 1))
              j += 1
              next
            end
            return nil if strict
            exp_seen = false if ne == 0
            done = true
            break
          end
          break unless __digit?(c)
          # an exponent past the Integer range is CRuby's overflow:
          # Infinity, or zero for a negative one
          if eval_exp > ecap
            eovf = true
          else
            eval_exp = eval_exp * 10 + (c - 48)
          end
          ne += 1
          j += 1
        end
      end
    end
    # trailing blanks; anything after them is invalid when strict
    if !done
      j += 1 while j < n && __space?(s.getbyte(j))
      return nil if strict && j < n
    end
    return nil if strict && ((ni == 0 && nf == 0) || (exp_seen && ne == 0))
    if eovf && digits.any? { |d| d != 0 }
      return esign > 0 ? __inf(sign) : __zero(sign)
    end
    BigDecimal.new(sign, eovf ? __no_digits : digits.reverse, esign * eval_exp - nf)
  end

  def coerce(other) = [__arg(other), self]

  # An operand as a BigDecimal. A Rational is divided out as CRuby's
  # GetBDValueWithPrec does it (GetCoercePrec): to the digits asked for, or
  # with none to the receiver's width in 9-digit words (BASE_FIG, aligned
  # on the decimal point), and at least 32 digits.
  def __arg(other, digs = 0)
    return BigDecimal.__from(other) unless other.is_a?(Rational)
    prec = digs
    if prec == 0 && @__sp_kind == 0 && @__sp_sign != 0
      hi = @__sp_digits.length + @__sp_exp - 1
      prec = (hi / 9 - @__sp_exp / 9 + 1) * 9
    end
    prec = 32 if prec < 32
    BigDecimal.__from(other.numerator).__quotient(BigDecimal.__from(other.denominator), prec)
  end

  # A BigDecimal is immutable: dup and clone are the value itself.
  def dup = self
  def clone(freeze: true) = self

  # ---- arithmetic ----

  # the signed sum of (s1, a, e) and (s2, b, e2)
  def self.__add(s1, a, e1, s2, b, e2)
    # a zero adds nothing (and must not align the other's digits to its
    # exponent: 1e100000000000000000 + 0)
    return BigDecimal.new(s2, b, e2) if s1 == 0
    return BigDecimal.new(s1, a, e1) if s2 == 0
    e = e1 < e2 ? e1 : e2
    x = __shift_mag(a, e1 - e)
    y = __shift_mag(b, e2 - e)
    return BigDecimal.new(s1, __add_mag(x, y), e) if s1 == s2
    c = __cmp_mag(x, y)
    return BigDecimal.new(0, __no_digits, 0) if c == 0
    c > 0 ? BigDecimal.new(s1, __sub_mag(x, y), e) : BigDecimal.new(s2, __sub_mag(y, x), e)
  end

  # x + ys * y, ys 1 or -1. NaN absorbs everything, infinities of opposite
  # signs make NaN, and a sum of two zeros is -0 only when both are.
  def self.__sum(x, y, ys)
    return __chk(__nan, false) if x.__kind == 1 || y.__kind == 1
    if x.__kind == 2 || y.__kind == 2
      a = x.__kind == 2 ? x.__sign : 0
      b = y.__kind == 2 ? y.__sign * ys : 0
      return __nan_to if a != 0 && b != 0 && a != b
      return __inf_to(a != 0 ? a : b)
    end
    return __zero(x.__signbit < 0 && y.__signbit * ys < 0 ? -1 : 1) if x.__sign == 0 && y.__sign == 0
    __add(x.__sign, x.__digits, x.__exp, y.__sign * ys, y.__digits, y.__exp)
  end

  # + - * round to BigDecimal.limit when one is set.
  def +(other) = BigDecimal.__sum(self, __arg(other), 1).__limited
  def -(other) = BigDecimal.__sum(self, __arg(other), -1).__limited
  def *(other) = __product(__arg(other)).__limited

  # The sign of a product or quotient is the product of the sign bits, so
  # a zero result can be -0. Infinity times zero is NaN.
  def __product(o)
    return BigDecimal.__nan_to if @__sp_kind == 1 || o.__kind == 1
    s = __signbit * o.__signbit
    if @__sp_kind == 2 || o.__kind == 2
      return BigDecimal.__nan_to if zero? || o.zero?
      return BigDecimal.__inf_to(s)
    end
    BigDecimal.new(s, BigDecimal.__mul_mag(@__sp_digits, o.__digits), @__sp_exp + o.__exp)
  end

  def /(other) = __quotient(__arg(other), 0)

  # self / o to ix significant digits; ix 0 is CRuby's choice for /, the
  # larger operand's precision plus 16 (BIGDECIMAL_DOUBLE_FIGURES), at
  # least 32, and at most BigDecimal.limit when one is set. A nonzero
  # divided by zero is an infinity ("Divide by zero" under
  # EXCEPTION_ZERODIVIDE), 0 / 0 and Infinity / Infinity are NaN, and a
  # finite divided by an infinity is a signed zero.
  def __quotient(o, ix)
    return BigDecimal.__nan_to if @__sp_kind == 1 || o.__kind == 1
    s = __signbit * o.__signbit
    return o.__kind == 2 ? BigDecimal.__nan_to : BigDecimal.__inf_to(s) if @__sp_kind == 2
    if o.__kind == 2
      # CRuby's VpIsDefOP sends a finite / Infinity to its Infinity exit
      # with the zero it made, which is not +Infinity: under
      # EXCEPTION_INFINITY that raises "results to '-Infinity'"
      raise FloatDomainError, "Computation results to '-Infinity'" if MODES[0] & EXCEPTION_INFINITY != 0
      return BigDecimal.__zero(s)
    end
    if o.__sign == 0
      return BigDecimal.__nan_to if @__sp_sign == 0
      raise FloatDomainError, "Divide by zero" if MODES[0] & EXCEPTION_ZERODIVIDE != 0
      return BigDecimal.__chk(BigDecimal.__inf(s), false)
    end
    return BigDecimal.__zero(s) if @__sp_sign == 0
    if ix == 0
      ix = precision > o.precision ? precision : o.precision
      # (an exponent near the Integer maximum has a precision near it; no
      # quotient carries that many digits, so the count stops well short)
      ix = ix > EXP_MAX / 4 ? EXP_MAX / 4 : ix + 16
      ix = 32 if ix < 32
      ix = MODES[2] if MODES[2] > 0 && MODES[2] < ix
    end
    ix = EXP_MAX / 4 if ix > EXP_MAX / 4
    b = o.__digits
    # scale the dividend so the quotient has at least ix + 1 digits
    k = ix + 1 + b.length - @__sp_digits.length
    k = 0 if k < 0
    # A quotient that terminates does so within 4 digits per divisor digit
    # (the divisor's factors of 2 and 5), so try that first: ix follows the
    # operands' precision, which counts an exponent's zeros, and 1e1000000000
    # / 4 needs no billion-digit shift.
    kt = 4 * b.length + 1
    if kt < k
      rt = BigDecimal.__no_digits
      qt = BigDecimal.__divmod_mag(BigDecimal.__shift_mag(@__sp_digits, kt), b, rt)
      return BigDecimal.new(s, qt, @__sp_exp - o.__exp - kt).__round_sig(ix) if rt.empty?
    end
    rr = BigDecimal.__no_digits
    q = BigDecimal.__divmod_mag(BigDecimal.__shift_mag(@__sp_digits, k), b, rr)
    e = @__sp_exp - o.__exp - k
    # a nonzero remainder is a sticky 1 below the last digit, so every
    # rounding sees the exact quotient's side of each boundary
    unless rr.empty?
      q = [1] + q
      e -= 1
    end
    BigDecimal.new(s, q, e).__round_sig(ix)
  end

  # This value rounded to n significant digits (CRuby's VpLeftRound) in the
  # rounding mode; n 0 leaves it, as do NaN, the infinities and zeros.
  def __round_sig(n)
    return self if n == 0 || @__sp_kind != 0 || @__sp_sign == 0 || @__sp_digits.length <= n
    __round_places(n - exponent, BigDecimal.__rmode)
  end

  # A digit count as CRuby's check_int_precision reads it.
  def self.__digits_arg(n)
    i = __precision(n)
    raise ArgumentError, "negative precision" if i < 0
    i
  end

  # The sum, difference and product rounded to n significant digits in
  # place of the limit (n = 0: as + - * are).
  def add(other, n)
    d = BigDecimal.__digits_arg(n)
    return self + other if d == 0
    BigDecimal.__sum(self, __arg(other, d), 1).__round_sig(d)
  end

  def sub(other, n)
    d = BigDecimal.__digits_arg(n)
    return self - other if d == 0
    BigDecimal.__sum(self, __arg(other, d), -1).__round_sig(d)
  end

  def mult(other, n)
    d = BigDecimal.__digits_arg(n)
    return self * other if d == 0
    __product(__arg(other, d)).__round_sig(d)
  end

  # div(v) is the floored quotient, an Integer; div(v, n) the quotient to n
  # significant digits (n = 0: as / does).
  def div(other, *args)
    raise ArgumentError, "wrong number of arguments (given #{args.length + 1}, expected 1..2)" if args.length > 1
    return __divmod(__arg(other), false)[0].to_i if args.length == 0 || args[0].nil?
    d = BigDecimal.__digits_arg(args[0])
    __quotient(__arg(other, d), d)
  end

  def quo(other, *args)
    raise ArgumentError, "wrong number of arguments (given #{args.length + 1}, expected 1..2)" if args.length > 1
    d = args.length == 1 ? BigDecimal.__digits_arg(args[0]) : 0
    __quotient(__arg(other, d), d)
  end

  # [quotient, modulus] as CRuby's BigDecimal_DoDivmod makes them: the
  # quotient an integral BigDecimal rounded toward negative infinity
  # (toward zero when truncate), the modulus self - quotient * o, exact.
  # A zero divisor raises, unlike /.
  def __divmod(o, truncate)
    if @__sp_kind == 1 || o.__kind == 1 || (@__sp_kind == 2 && o.__kind == 2)
      return [BigDecimal.__nan, BigDecimal.__nan]
    end
    raise ZeroDivisionError, "divided by 0" if o.zero?
    return [BigDecimal.__inf(@__sp_sign == o.__sign ? 1 : -1), BigDecimal.__nan] if @__sp_kind == 2
    return [BigDecimal.__zero(1), self] if @__sp_sign == 0
    if o.__kind == 2
      return [BigDecimal.new(-1, [1], 0), o] if !truncate && @__sp_sign != o.__sign
      return [BigDecimal.__zero(1), self]
    end
    # the integer part of |self| / |o|, self = A * 10**ea and o = B * 10**eb
    d = @__sp_exp - o.__exp
    a = d >= 0 ? BigDecimal.__shift_mag(@__sp_digits, d) : @__sp_digits
    b = d >= 0 ? o.__digits : BigDecimal.__shift_mag(o.__digits, -d)
    dv = BigDecimal.new(@__sp_sign * o.__sign, BigDecimal.__divmod_mag(a, b, BigDecimal.__no_digits), 0)
    # exact, whatever the limit (CRuby clears it here)
    md = BigDecimal.__sum(self, dv.__product(o), -1)
    if !truncate && !md.zero? && @__sp_sign != o.__sign
      dv = BigDecimal.__sum(dv, BigDecimal.new(1, [1], 0), -1)
      md = BigDecimal.__sum(md, o, 1)
    end
    [dv, md]
  end

  # a % b = a - b * (a / b).floor, with the modulus taking b's sign;
  # remainder truncates instead, the result taking a's.
  def %(other) = BigDecimal.__chk(__divmod(__arg(other), false)[1], false)
  alias modulo %
  def remainder(other) = BigDecimal.__chk(__divmod(__arg(other), true)[1], false)

  # [Integer quotient, BigDecimal modulus], as bigdecimal 4.0 answers.
  def divmod(other)
    r = __divmod(__arg(other), false)
    m = BigDecimal.__chk(r[1], false)
    [BigDecimal.__chk(r[0], false).to_i, m]
  end

  def -@
    return BigDecimal.__chk(self, false) if @__sp_kind == 1
    return BigDecimal.__chk(BigDecimal.__inf(-@__sp_sign), false) if @__sp_kind == 2
    return BigDecimal.__zero(@__sp_negz ? 1 : -1) if @__sp_sign == 0
    BigDecimal.new(-@__sp_sign, @__sp_digits, @__sp_exp)
  end

  def +@ = self

  def abs
    return BigDecimal.__chk(self, false) if @__sp_kind == 1
    return BigDecimal.__chk(BigDecimal.__inf(1), false) if @__sp_kind == 2
    BigDecimal.new(@__sp_sign == 0 ? 0 : 1, @__sp_digits, @__sp_exp)
  end

  def zero? = @__sp_kind == 0 && @__sp_sign == 0
  def nonzero? = zero? ? nil : self
  # -0 is neither negative? nor positive?, NaN neither, as in CRuby.
  def negative? = @__sp_sign < 0
  def positive? = @__sp_sign > 0
  def nan? = @__sp_kind == 1
  def infinite? = @__sp_kind == 2 ? @__sp_sign : nil
  def finite? = @__sp_kind == 0

  def sign
    return SIGN_NaN if @__sp_kind == 1
    return @__sp_sign * SIGN_POSITIVE_INFINITE if @__sp_kind == 2
    return @__sp_negz ? SIGN_NEGATIVE_ZERO : SIGN_POSITIVE_ZERO if @__sp_sign == 0
    @__sp_sign * SIGN_POSITIVE_FINITE
  end

  # FloatDomainError's message for a NaN or an infinity made an Integer.
  def __domain_msg
    return "Computation results in 'NaN' (Not a Number)" if @__sp_kind == 1
    @__sp_sign > 0 ? "Computation results in 'Infinity'" : "Computation results in '-Infinity'"
  end

  # ---- rounding ----

  # A mode argument -- a ROUND_* Integer or a Symbol -- as its Integer.
  # The Symbols are CRuby's: :default is half up (CRuby's ROUND_HALF_UP
  # default, not the current mode), :truncate and :banker alias :down and
  # :half_even, :ceil aliases :ceiling.
  def self.__round_mode(mode)
    case mode
    when ROUND_UP, :up then ROUND_UP
    when ROUND_DOWN, :down, :truncate then ROUND_DOWN
    when ROUND_HALF_UP, :half_up, :default then ROUND_HALF_UP
    when ROUND_HALF_DOWN, :half_down then ROUND_HALF_DOWN
    when ROUND_CEILING, :ceiling, :ceil then ROUND_CEILING
    when ROUND_FLOOR, :floor then ROUND_FLOOR
    when ROUND_HALF_EVEN, :half_even, :banker then ROUND_HALF_EVEN
    else
      raise ArgumentError, "invalid rounding mode (#{mode})"
    end
  end

  # The place count as CRuby's NUM2INT reads it: an Integer, a Float
  # truncated, anything else through to_int, which must answer an
  # Integer; nil and the rest are a TypeError, before any value is looked
  # at.
  # (Every return goes through to_i: Spinel types a returned parameter by
  # what callers pass, so `return n` would hand back a poly value, and the
  # exponents and digit arrays computed from it would all be poly.)
  def self.__precision(n)
    return n.to_i if n.is_a?(Integer) || n.is_a?(Float)
    raise TypeError, "no implicit conversion from nil to integer" if n.nil?
    raise TypeError, "no implicit conversion of #{n.class} into Integer" unless n.respond_to?(:to_int)
    i = n.to_int
    return i.to_i if i.is_a?(Integer)
    raise TypeError, "can't convert #{n.class} to Integer (#{n.class}#to_int gives #{i.class})"
  end

  # round(), round(n) and round(n, mode), in the rounding mode when none
  # is given. No argument, or a single n < 1, answers an Integer (CRuby's
  # rule); a positive n, an explicit mode or half: answers a BigDecimal. `n`
  # counts decimal places, so a negative n rounds to a power of ten.
  # half: :up, :down or :even (or a String, any case) picks the half-way
  # rule; half: nil the current mode.
  #
  # The digit to drop at the rounding position is `v`, whether any nonzero
  # digit follows it `further`, and the kept magnitude is `q`. initialize
  # strips zeros at both ends of the mantissa, so digits[0] is nonzero; when
  # anything is dropped there is therefore a nonzero digit below the
  # position, and `further` is just "was more than one digit dropped".
  def round(*args, half: :__none)
    raise ArgumentError, "wrong number of arguments (given #{args.length}, expected 0..2)" if args.length > 2
    raise ArgumentError, "wrong number of arguments (given #{args.length + 1}, expected 0..2)" if args.length == 2 && half != :__none
    mode = BigDecimal.__rmode
    if args.length == 0
      n = 0
      to_int = half == :__none
    elsif args.length == 1
      n = BigDecimal.__precision(args[0])
      to_int = n < 1 && half == :__none
    else
      n = BigDecimal.__precision(args[0])
      mode = BigDecimal.__round_mode(args[1])
      to_int = false
    end
    mode = BigDecimal.__half_mode(half) unless half == :__none || half.nil?
    # an Integer cannot hold NaN or an infinity; a BigDecimal result is the
    # value itself, whatever the digits and mode
    if @__sp_kind != 0
      raise FloatDomainError, __domain_msg if to_int
      return BigDecimal.__chk(self, false)
    end
    r = __round_places(n, mode)
    to_int ? r.to_i : r
  end

  # This finite value rounded to n decimal places in mode: always a
  # BigDecimal, so the arithmetic built on it (/, add, the digit-taking
  # methods) answers one type where round's Integer-or-BigDecimal would
  # make every result a poly value.
  def __round_places(n, mode)
    return self if @__sp_kind != 0
    return BigDecimal.__zero(__signbit) if @__sp_sign == 0
    # CRuby rounds from a base-1e9 digit array, so when the rounding
    # position falls left of the first stored group -- the value is far
    # below the unit -- every mode but CEILING and FLOOR truncates to zero,
    # and those two answer the unit. `exp10` is CRuby's VpExponent10 (digits
    # before the decimal point) and 9 is its BASE_FIG on a 64-bit build.
    exp10 = @__sp_digits.length + @__sp_exp
    if n + 9 * ((exp10 + 8) / 9) < 0
      return BigDecimal.new(1, [1], -n) if mode == ROUND_CEILING && @__sp_sign > 0
      return BigDecimal.new(-1, [1], -n) if mode == ROUND_FLOOR && @__sp_sign < 0
      return BigDecimal.__zero(@__sp_sign)
    end
    # value * 10 ** n is M * 10 ** (exp + n); a nonnegative power is already
    # on a rounding boundary, so nothing drops.
    return self if @__sp_exp + n >= 0
    drop = -(@__sp_exp + n)
    q = drop < @__sp_digits.length ? BigDecimal.__slice(@__sp_digits, drop, @__sp_digits.length - drop) : BigDecimal.__no_digits
    v = drop <= @__sp_digits.length ? @__sp_digits[drop - 1] : 0
    further = drop >= 2
    inc = false
    case mode
    when ROUND_UP
      inc = true
    when ROUND_DOWN
      inc = false
    when ROUND_HALF_UP
      inc = v >= 5
    when ROUND_HALF_DOWN
      inc = v > 5 || (v == 5 && further)
    when ROUND_CEILING
      inc = @__sp_sign > 0
    when ROUND_FLOOR
      inc = @__sp_sign < 0
    when ROUND_HALF_EVEN
      if v > 5
        inc = true
      elsif v == 5
        inc = further || (q.length > 0 && q[0] % 2 == 1)
      end
    end
    out = inc ? BigDecimal.__add_mag(q, [1]) : q
    # a negative that rounds to zero is -0.0, as in CRuby
    return BigDecimal.__zero(@__sp_sign) if out.length == 0
    BigDecimal.new(@__sp_sign, out, -n)
  end

  # half: :up / :down / :even, a Symbol or a String in any case
  def self.__half_mode(h)
    s = h.is_a?(Symbol) ? h.to_s : (h.is_a?(String) ? h : nil)
    raise ArgumentError, "invalid rounding mode (#{h.inspect})" if s.nil?
    d = s.downcase
    return ROUND_HALF_UP if d == "up"
    return ROUND_HALF_DOWN if d == "down"
    return ROUND_HALF_EVEN if d == "even"
    raise ArgumentError, "invalid rounding mode (#{s})"
  end

  # floor(), ceil() and truncate() answer an Integer; given n they answer a
  # BigDecimal rounded to n places in that direction, as round(n, mode) does.
  def floor(*args) = __round_toward(ROUND_FLOOR, args)
  def ceil(*args) = __round_toward(ROUND_CEILING, args)
  def truncate(*args) = __round_toward(ROUND_DOWN, args)

  def __round_toward(mode, args)
    raise ArgumentError, "wrong number of arguments (given #{args.length}, expected 0..1)" if args.length > 1
    return round(args[0], mode) if args.length == 1
    raise FloatDomainError, __domain_msg if @__sp_kind != 0
    return 0 if @__sp_sign == 0
    __round_places(0, mode).to_i
  end

  # nil when either side is NaN, as for a non-number
  def <=>(other)
    return nil unless other.is_a?(BigDecimal) || other.is_a?(Integer) || other.is_a?(Float) || other.is_a?(Rational)
    o = __arg(other)
    return nil if @__sp_kind == 1 || o.__kind == 1
    return (@__sp_kind == 2 ? @__sp_sign : 0) <=> (o.__kind == 2 ? o.__sign : 0) if @__sp_kind == 2 || o.__kind == 2
    BigDecimal.__cmp_finite(self, o)
  end

  # <=> of two finite values by sign, leading position and then digits,
  # never aligning them to the smaller exponent
  def self.__cmp_finite(x, y)
    sx = x.__sign
    sy = y.__sign
    return sx <=> sy if sx != sy
    return 0 if sx == 0
    a = x.__digits
    b = y.__digits
    ex = a.length + x.__exp
    ey = b.length + y.__exp
    return (ex <=> ey) * sx if ex != ey
    c = a.length >= b.length ? __cmp_mag(a, __shift_mag(b, a.length - b.length)) : __cmp_mag(__shift_mag(a, b.length - a.length), b)
    c * sx
  end

  def ==(other)
    return false unless other.is_a?(BigDecimal) || other.is_a?(Integer) || other.is_a?(Float) || other.is_a?(Rational)
    (self <=> other) == 0
  end

  # CRuby's relational operators answer false when NaN is either side,
  # where Comparable's would raise on the nil from <=>. A non-number still
  # raises Comparable's ArgumentError.
  def <(other)
    c = __rel(other)
    !c.nil? && c < 0
  end

  def <=(other)
    c = __rel(other)
    !c.nil? && c <= 0
  end

  def >(other)
    c = __rel(other)
    !c.nil? && c > 0
  end

  def >=(other)
    c = __rel(other)
    !c.nil? && c >= 0
  end

  def __rel(other)
    unless other.is_a?(BigDecimal) || other.is_a?(Integer) || other.is_a?(Float) || other.is_a?(Rational)
      raise ArgumentError, "comparison of BigDecimal with #{other.nil? ? "nil" : other.class} failed"
    end
    self <=> other
  end

  def __mantissa_s
    s = +""
    i = @__sp_digits.length - 1
    while i >= 0
      s << @__sp_digits[i].to_s
      i -= 1
    end
    s
  end

  def to_f
    return Float::NAN if @__sp_kind == 1
    return @__sp_sign > 0 ? Float::INFINITY : -Float::INFINITY if @__sp_kind == 2
    return @__sp_negz ? -0.0 : 0.0 if @__sp_sign == 0
    "#{@__sp_sign < 0 ? "-" : ""}#{__mantissa_s}e#{@__sp_exp}".to_f
  end

  def to_i
    raise FloatDomainError, __domain_msg if @__sp_kind != 0
    return 0 if @__sp_sign == 0
    m = __mantissa_s
    n = @__sp_exp >= 0 ? (m + "0" * @__sp_exp).to_i : (m.length + @__sp_exp > 0 ? m[0, m.length + @__sp_exp].to_i : 0)
    @__sp_sign < 0 ? -n : n
  end

  alias to_int to_i

  # The exact value as a Rational, within Integer's range for the
  # numerator and the power of ten below it.
  def to_r
    raise FloatDomainError, __domain_msg if @__sp_kind != 0
    return Rational(0, 1) if @__sp_sign == 0
    m = @__sp_sign * __mantissa_s.to_i
    return Rational(m * 10**@__sp_exp, 1) if @__sp_exp >= 0
    Rational(m, 10**-@__sp_exp)
  end

  # ---- introspection ----

  # n of to_s's 0.xxxen form; 0 for a zero, NaN and the infinities.
  def exponent = @__sp_kind == 0 && @__sp_sign != 0 ? @__sp_digits.length + @__sp_exp : 0

  # The form of Marshal: the digits that CRuby has room for, a colon and to_s.
  # CRuby holds 9 digits in a word, and the words start at the decimal point.
  def _dump(level = 0)
    words = @__sp_kind == 0 && @__sp_sign != 0 ? -(-(@__sp_digits.length + @__sp_exp)).div(9) - @__sp_exp.div(9) : 1
    "#{words * 9}:#{__format([])}".b
  end

  def self._load(str)
    s = String.new(str)
    raise ArgumentError, "string contains null byte" if s.include?("\0")
    n = s.bytesize
    i = 0
    while i < n
      b = s.getbyte(i)
      break if b == 58
      raise TypeError, "load failed: invalid character in the marshaled string" unless __digit?(b)
      i += 1
    end
    rest = i + 1 < n ? s.byteslice(i + 1, n - i - 1) : ""
    __chk(__parse(rest), false)
  end

  # Digits after the decimal point, trailing zeros not counted.
  def scale = @__sp_kind == 0 && @__sp_exp < 0 ? -@__sp_exp : 0

  # Digits written out with no exponent and no zeros at either end: those
  # of the integer part (none below one), then the scale's. 1e20 has 21,
  # 0.01 has 2.
  def precision
    e = exponent
    (e > 0 ? e : 0) + scale
  end

  def precision_scale = [precision, scale]
  def n_significant_digits = @__sp_digits.length

  # [sign, significant digits, 10, exponent]; the sign is 0 for NaN and -1
  # for -0 and -Infinity.
  def split
    return [0, "NaN", 10, 0] if @__sp_kind == 1
    return [@__sp_sign, "Infinity", 10, 0] if @__sp_kind == 2
    return [__signbit, "0", 10, 0] if @__sp_sign == 0
    [@__sp_sign, __mantissa_s, 10, exponent]
  end

  # The integer part and the fraction, each keeping the value's sign
  # (-0.5.fix and -1.frac are -0.0); NaN and the infinities answer
  # themselves.
  def fix
    return BigDecimal.__chk(self, false) if @__sp_kind != 0
    return BigDecimal.__zero(__signbit) if @__sp_sign == 0 || @__sp_digits.length + @__sp_exp <= 0
    return self if @__sp_exp >= 0
    BigDecimal.new(@__sp_sign, BigDecimal.__slice(@__sp_digits, -@__sp_exp, @__sp_digits.length + @__sp_exp), 0)
  end

  def frac
    return BigDecimal.__chk(self, false) if @__sp_kind != 0
    return BigDecimal.__zero(__signbit) if @__sp_sign == 0 || @__sp_exp >= 0
    return self if @__sp_digits.length + @__sp_exp <= 0
    BigDecimal.new(@__sp_sign, BigDecimal.__slice(@__sp_digits, 0, -@__sp_exp), @__sp_exp)
  end

  # eql? is ==, as in CRuby, so 1.0 and 1 are one Hash key; to_s is
  # normalised, so equal values hash alike. -0 and 0 hash apart, as they
  # do in CRuby.
  alias eql? ==
  def hash = __format([]).hash

  # to_s, to_s(fmt): the 0.xxxen form, or CRuby's formats. fmt is a
  # positive Integer (group digits) or a String: an optional leading "+"
  # (a positive value gets a "+") or " " (a space), then digits (a space
  # after each group of that many digits, counted out from the decimal
  # point), then "F" for plain notation. Blanks after the first character
  # are skipped and any other character ends the format, as in CRuby's
  # BigDecimal_to_s. NaN and the negative values take no "+" or space, and
  # zeros and the special values are never grouped.
  def to_s(*args) = __format(args)

  def __format(args)
    raise ArgumentError, "wrong number of arguments (given #{args.length}, expected 0..1)" if args.length > 1
    fixed = false
    plus = ""
    group = 0
    if args.length == 1
      f = args[0]
      if f.is_a?(String)
        i = 0
        if f.start_with?(" ")
          plus = " "
          i = 1
        elsif f.start_with?("+")
          plus = "+"
          i = 1
        end
        while i < f.length
          c = f[i]
          i += 1
          next if c == " " || c == "\t" || c == "\n" || c == "\v" || c == "\f" || c == "\r"
          if c >= "0" && c <= "9"
            group = group * 10 + c.to_i
          else
            fixed = true if c == "F" || c == "f"
            break
          end
        end
      else
        group = BigDecimal.__precision(f)
        raise ArgumentError, "argument must be positive" if group <= 0
      end
    end
    return "NaN" if @__sp_kind == 1
    return @__sp_sign > 0 ? "#{plus}Infinity" : "-Infinity" if @__sp_kind == 2
    return @__sp_negz ? "-0.0" : "#{plus}0.0" if @__sp_sign == 0
    sign = @__sp_sign < 0 ? "-" : plus
    m = __mantissa_s
    e = m.length + @__sp_exp
    unless fixed
      m = BigDecimal.__group_from_left(m, group) if group > 0
      return "#{sign}0.#{m}e#{e}"
    end
    # e digits before the point: the mantissa's first e, padded with zeros
    # when it is shorter; none (a "0") when e <= 0
    int = e <= 0 ? "0" : (e >= m.length ? m + "0" * (e - m.length) : m[0, e])
    frac = e >= m.length ? "0" : (e > 0 ? m[e, m.length - e] : "0" * -e + m)
    if group > 0
      int = BigDecimal.__group_from_right(int, group) if e > 0
      frac = BigDecimal.__group_from_left(frac, group) if e < m.length
    end
    "#{sign}#{int}.#{frac}"
  end

  # s with a space after every n characters, counted from its start
  # ("12345 67891") or from its end ("1 234 567").
  def self.__group_from_left(s, n)
    out = +""
    i = 0
    while i < s.length
      out << " " if i > 0 && i % n == 0
      out << s[i]
      i += 1
    end
    out
  end

  def self.__group_from_right(s, n)
    out = +""
    i = 0
    while i < s.length
      out << " " if i > 0 && (s.length - i) % n == 0
      out << s[i]
      i += 1
    end
    out
  end

  # the 0.xxxen form, also when a program overrides to_s
  def inspect = __format([])

  # ---- powers and roots ----
  #
  # power, **, sqrt and BigMath.log / BigMath.exp below are bigdecimal
  # 4.0.1's lib/bigdecimal.rb (Ruby's license or BSD-2-Clause, as the gem),
  # ported: loops for Integer#step, & for allbits?, round(n, mode) with the
  # current mode where the gem's round(n) reads it (so the answer is always
  # a BigDecimal), and __nan_to / __inf_result for the gem's
  # Internal.nan_computation_result / infinity_computation_result.

  # The gem's Internal.infinity_computation_result: Infinity, or
  # FloatDomainError under EXCEPTION_INFINITY.
  def self.__inf_result = __chk(__inf(1), false)

  # CRuby's BIGDECIMAL_DOUBLE_FIGURES (1 + DBL_DIG).
  def self.double_fig = 16

  # The largest Integer: 2**63 - 1, or 2**31 - 1 on a 32-bit build.
  EXP_MAX = ((1 << (0.size * 8 - 2)) - 1) * 2 + 1

  # self * 10 ** i, exactly
  def _decimal_shift(i)
    return self if @__sp_kind != 0 || @__sp_sign == 0
    BigDecimal.new(@__sp_sign, @__sp_digits, @__sp_exp + i)
  end

  # A power or BigMath operand as a BigDecimal: an Integer or a Float as
  # BigDecimal() takes it, a Rational to prec digits (at least 32).
  def self.__coerce_math(x, prec)
    return x if x.is_a?(BigDecimal)
    return BigDecimal.__from(x) if x.is_a?(Integer) || x.is_a?(Float)
    if x.is_a?(Rational)
      d = prec > 2 * double_fig ? prec : 2 * double_fig
      return BigDecimal.__from(x.numerator).__quotient(BigDecimal.__from(x.denominator), d)
    end
    raise ArgumentError, "#{x.inspect} can't be coerced into BigDecimal"
  end

  # The gem's Internal.coerce_validate_prec.
  def self.__validate_prec(prec, name, accept_zero)
    return __prec_range(prec.to_i, name, accept_zero) if prec.is_a?(Integer)
    raise TypeError, "no implicit conversion of #{prec.class} into Integer" unless prec.respond_to?(:to_int)
    i = prec.to_int
    return __prec_range(i.to_i, name, accept_zero) if i.is_a?(Integer)
    raise TypeError, "can't convert #{prec.class} to Integer"
  end

  def self.__prec_range(prec, name, accept_zero)
    if accept_zero
      raise ArgumentError, "Negative precision for #{name}" if prec < 0
    else
      raise ArgumentError, "Zero or negative precision for #{name}" if prec <= 0
    end
    prec
  end

  # x ** n for an Integer, Float, Rational or BigDecimal n: an Integer
  # exponent is exact (a negative one through /); any other through
  # BigMath.exp and BigMath.log, to the operands' digits plus 16.
  def **(y)
    raise TypeError, "wrong argument type NilClass" if y.nil?
    raise TypeError, "#{y.class} can't be coerced into BigDecimal" unless y.is_a?(BigDecimal) || y.is_a?(Integer) || y.is_a?(Float) || y.is_a?(Rational)
    power(y)
  end

  def power(y, *args)
    raise ArgumentError, "wrong number of arguments (given #{args.length + 1}, expected 1..2)" if args.length > 1
    prec = BigDecimal.__validate_prec(args.length == 1 ? args[0] : 0, "power", true)
    x = self
    y = BigDecimal.__coerce_math(y, prec != 0 ? prec : n_significant_digits)

    return BigDecimal.__nan_to if x.nan? || y.nan?
    return BigDecimal(1) if y.zero?

    if y.infinite?
      if x < 0
        return BigDecimal(0) if x < -1 && y.negative?
        return BigDecimal(0) if x > -1 && y.positive?
        raise Math::DomainError, "Result undefined for negative base raised to infinite power"
      elsif x < 1
        return y.positive? ? BigDecimal(0) : BigDecimal.__inf_result
      elsif x == 1
        return BigDecimal(1)
      else
        return y.positive? ? BigDecimal.__inf_result : BigDecimal(0)
      end
    end

    if x.infinite? && y < 0
      # the result is +0 or -0; avoid overflow
      neg = x < 0 && y.frac.zero? && y % 2 == 1
      return neg ? -BigDecimal(0) : BigDecimal(0)
    end

    if x.zero?
      return BigDecimal(0) if y > 0
      return -BigDecimal.__inf_result if y.frac.zero? && y % 2 == 1 && x.sign == -1
      return BigDecimal.__inf_result
    elsif x < 0
      raise Math::DomainError, "Computation results in complex number" unless y.frac.zero?
      return y % 2 == 0 ? (-x).power(y, prec) : -(-x).power(y, prec)
    elsif x == 1
      return BigDecimal(1)
    end

    limit = BigDecimal.limit
    frac_part = y.frac

    if frac_part.zero? && prec == 0 && limit == 0
      # an Integer exponent with no precision: exact, by squaring
      int_part = y.fix.to_i
      neg = int_part < 0
      int_part = -int_part if neg
      ans = BigDecimal(1)
      n = 1
      xn = x
      while true
        ans *= xn if (int_part & n) != 0
        n <<= 1
        break if n > int_part
        xn *= xn
        # an exponent past the Integer range overflows or underflows: the
        # gem's (e * int_part / n >= 2**63 - 1), in Floats so the product
        # cannot overflow (EXP_MAX is 2**63 - 1 on a 64-bit build)
        e = xn.exponent.abs - 1
        if e > 0 && e.to_f * int_part / n >= EXP_MAX.to_f
          r = (xn.exponent > 0) != neg ? BigDecimal.__inf_result : BigDecimal(0)
          return int_part.even? || x > 0 ? r : -r
        end
      end
      return neg ? BigDecimal(1) / ans : ans
    end

    result_prec = prec
    if result_prec == 0
      result_prec = x.n_significant_digits
      result_prec = y.n_significant_digits if y.n_significant_digits > result_prec
      result_prec = BigDecimal.double_fig if BigDecimal.double_fig > result_prec
      result_prec += BigDecimal.double_fig
      result_prec = limit if limit != 0 && limit < result_prec
    end
    prec2 = result_prec + BigDecimal.double_fig

    if y < 0
      inv = x.power(-y, prec2)
      return BigDecimal(0) if inv.infinite?
      return BigDecimal.__inf_result if inv.zero?
      return BigDecimal(1).div(inv, result_prec)
    end

    if frac_part.zero? && y.exponent < Math.log(result_prec) * 5 + 20
      # an Integer exponent, not too large: squaring at prec2 digits
      pow_prec = prec2 + y.exponent
      n = 1
      xn = x
      ans = BigDecimal(1)
      int_part = y.fix.to_i
      while true
        ans = ans.mult(xn, pow_prec) if (int_part & n) != 0
        n <<= 1
        break if n > int_part
        xn = xn.mult(xn, pow_prec)
      end
      ans.mult(1, result_prec)
    else
      if x > 1 && x.finite?
        # exp(z, prec) needs prec + max(z.exponent, 0) digits for z > 0;
        # estimate (y * log(x)).exponent
        logx_exponent = x < 2 ? (x - 1).exponent : Math.log10(x.exponent.to_f).round
        ylogx_exponent = y.exponent + logx_exponent
        prec2 += ylogx_exponent if ylogx_exponent > 0
      end
      BigMath.exp(BigMath.log(x, prec2).mult(y, prec2), result_prec)
    end
  end

  # The square root to at least prec significant digits (0: the value's
  # digits plus 16), by Newton's method from Math.sqrt's Float.
  def sqrt(prec)
    prec = BigDecimal.__validate_prec(prec, "sqrt", true)
    return BigDecimal.__inf_result if infinite? == 1
    raise FloatDomainError, "sqrt of negative value" if self < 0
    raise FloatDomainError, "sqrt of 'NaN'(Not a Number)" if nan?
    return self if zero?

    if prec == 0
      limit = BigDecimal.limit
      prec = n_significant_digits + BigDecimal.double_fig
      prec = limit if limit != 0 && limit < prec
    end

    ex = exponent / 2
    x = _decimal_shift(-2 * ex)
    y = BigDecimal(Math.sqrt(x.to_f))
    precs = [prec + BigDecimal.double_fig]
    precs << 2 + precs.last / 2 while precs.last > BigDecimal.double_fig
    precs.reverse_each do |p|
      y = y.add(x.div(y, p), p).div(2, p)
    end
    y._decimal_shift(ex).mult(1, prec)
  end

  NAN = BigDecimal.new(0, __no_digits, 0, 1)
  INFINITY = BigDecimal.new(1, __no_digits, 0, 2)
end

module Kernel
  # BigDecimal(value), BigDecimal(value, digits), as CRuby's
  # rb_convert_to_BigDecimal: a String is parsed strictly, an Integer or a
  # BigDecimal is taken whole (digits does not round it), a Float is its
  # shortest decimal kept to 16 digits or, given digits (at most 16), rounded
  # to them, and a Rational is numerator.div(denominator, digits), which it
  # cannot omit.
  # With exception: false, invalid values and invalid precisions yield nil
  # instead of raising; non-boolean exception: values, non-integer digit
  # arguments, null bytes in Strings, and FloatDomainError from
  # BigDecimal.mode raise as in CRuby.
  def BigDecimal(v, *args, exception: true)
    raise ArgumentError, "wrong number of arguments (given #{args.length + 1}, expected 1..2)" if args.length > 1
    unless true.equal?(exception) || false.equal?(exception)
      raise ArgumentError, "expected true or false as exception: #{exception.inspect}"
    end
    if args.length == 1
      n = args[0]
      raise TypeError, "no implicit conversion of nil into Integer" if n.nil?
      digs = BigDecimal.__precision(n)
      if digs < 0
        return nil unless exception
        raise ArgumentError, "negative precision"
      end
    else
      digs = -1
    end
    exception ? BigDecimal.__convert(v, digs) : BigDecimal.__try_convert(v, digs)
  end
  module_function :BigDecimal
end

class BigDecimal
  # The body of BigDecimal(); digs is -1 when omitted. It returns a
  # BigDecimal or raises. bigdecimal/util's to_d methods call this
  # directly so their return stays non-nilable.
  def self.__convert(v, digs)
    raise TypeError, "can't convert #{v.inspect} into BigDecimal" if nil.equal?(v) || true.equal?(v) || false.equal?(v)
    return __chk(v, false) if v.is_a?(BigDecimal)
    return __parse(v.to_s) if v.is_a?(Integer)
    return __chk(__from_float(v, digs < 0 ? 0 : digs), false) if v.is_a?(Float)
    if v.is_a?(Rational)
      raise ArgumentError, "can't omit precision for a Rational." if digs < 0
      return __from(v.numerator).__quotient(__from(v.denominator), digs)
    end
    return __chk(__parse(v), false) if v.is_a?(String)
    if v.respond_to?(:to_str)
      s = v.to_str
      raise TypeError, "can't convert #{v.class} into BigDecimal" if s.nil?
      raise TypeError, "can't convert #{v.class} to String (#{v.class}#to_str gives #{s.class})" unless s.is_a?(String)
      return __chk(__parse(s), false)
    end
    raise TypeError, "can't convert #{v.class} into BigDecimal"
  end

  # The exception: false body of BigDecimal(); returns a BigDecimal or nil.
  def self.__try_convert(v, digs)
    return nil if nil.equal?(v) || true.equal?(v) || false.equal?(v)
    return __chk(v, false) if v.is_a?(BigDecimal)
    return __parse(v.to_s) if v.is_a?(Integer)
    if v.is_a?(Float)
      d = digs < 0 ? 0 : digs
      return nil if !v.nan? && !v.infinite? && v != 0.0 && d > double_fig
      return __chk(__from_float(v, d), false)
    end
    if v.is_a?(Rational)
      return nil if digs < 0
      return __from(v.numerator).__quotient(__from(v.denominator), digs)
    end
    if v.is_a?(String)
      b = __scan(v, true)
      return nil if b.nil?
      return __chk(b, false)
    end
    if v.respond_to?(:to_str)
      s = v.to_str
      return nil if s.nil?
      raise TypeError, "can't convert #{v.class} to String (#{v.class}#to_str gives #{s.class})" unless s.is_a?(String)
      b = __scan(s, true)
      return nil if b.nil?
      return __chk(b, false)
    end
    nil
  end
end

# BigMath.log and BigMath.exp, which require "bigdecimal" defines in
# CRuby (bigdecimal 4.0.1's lib/bigdecimal.rb, ported as power is above).
module BigMath
  # The natural logarithm of x to prec digits. A zero is -Infinity, a
  # negative raises Math::DomainError.
  def self.log(x, prec)
    prec = BigDecimal.__validate_prec(prec, "log", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    raise Math::DomainError, "Negative argument for log" if x < 0
    return -BigDecimal.__inf_result if x.zero?
    return BigDecimal.__inf_result if x.infinite?
    return BigDecimal(0) if x == 1

    BigDecimal.save_limit do
      BigDecimal.limit(0)
      __log(x, prec)
    end
  end

  # BigMath.log's body, run with no limit
  def self.__log(x, prec)
    prec2 = prec + BigDecimal.double_fig
    if x > 10 || x < 0.1
      log10 = log(BigDecimal(10), prec2)
      exponent = x.exponent
      x = x._decimal_shift(-exponent)
      if x < 0.3
        x *= 10
        exponent -= 1
      end
      return (log10 * exponent).add(log(x, prec2), prec)
    end

    x_minus_one_exponent = (x - 1).exponent

    # log(x) = log(sqrt(sqrt(sqrt(sqrt(x))))) * 2**sqrt_steps
    sqrt_steps = Integer.sqrt(prec2) + 3 * x_minus_one_exponent
    sqrt_steps = 0 if sqrt_steps < 0

    lg2 = 0.3010299956639812
    sqrt_prec = prec2 + (x_minus_one_exponent < 0 ? -x_minus_one_exponent : 0) + (sqrt_steps * lg2).ceil

    sqrt_steps.times do
      x = x.sqrt(sqrt_prec)
    end

    # Taylor series for log(x) around 1
    # log(x) = -log((1 + X) / (1 - X)) where X = (x - 1) / (x + 1)
    # log(x) = 2 * (X + X**3 / 3 + X**5 / 5 + X**7 / 7 + ...)
    x = (x - 1).div(x + 1, sqrt_prec)
    y = x
    x2 = x.mult(x, prec2)
    i = 1
    while true
      n = prec2 + x.exponent - y.exponent + x2.exponent
      break if n <= 0 || x.zero?
      x = x.mult(x2.__round_places(n - x2.exponent, BigDecimal.__rmode), n)
      y = y.add(x.div(2 * i + 1, n), prec2)
      i += 1
    end

    y.mult(2**(sqrt_steps + 1), prec)
  end

  # Taylor series for exp(x) around 0
  def self.__exp_taylor(x, prec)
    xn = BigDecimal(1)
    y = BigDecimal(1)
    i = 1
    while true
      n = prec + xn.exponent
      break if n <= 0 || xn.zero?
      xn = xn.mult(x, n).div(i, n)
      y = y.add(xn, prec)
      i += 1
    end
    y
  end

  # e ** x to prec digits.
  def self.exp(x, prec)
    prec = BigDecimal.__validate_prec(prec, "exp", false)
    x = BigDecimal.__coerce_math(x, prec)
    return BigDecimal.__nan_to if x.nan?
    return x.positive? ? BigDecimal.__inf_result : BigDecimal(0) if x.infinite?
    return BigDecimal(1) if x.zero?

    # exp(x * 10**cnt) = exp(x)**(10**cnt)
    cnt = x < -1 || x > 1 ? x.exponent : 0
    prec2 = prec + BigDecimal.double_fig + cnt
    x = x._decimal_shift(-cnt)

    # exp(x) = exp(small_prec_part + small_abs_part)
    #        = exp(small_prec_part) * exp(small_abs_part)
    x_small_prec = x.__round_places(Integer.sqrt(prec2), BigDecimal.__rmode)
    y = __exp_taylor(x_small_prec, prec2).mult(__exp_taylor(x.sub(x_small_prec, prec2), prec2), prec2)

    # exp(x * 10**k) = exp(x * 10**(k - 1)) ** 10
    cnt.times do
      y2 = y.mult(y, prec2)
      y5 = y2.mult(y2, prec2).mult(y, prec2)
      y = y5.mult(y5, prec2)
    end

    y.mult(1, prec)
  end
end
