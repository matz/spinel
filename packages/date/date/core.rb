# frozen_string_literal: true

class Date
  include Comparable

  Error = Class.new(ArgumentError)

  # ---------------------------------------------------------------------------
  # Class methods
  # ---------------------------------------------------------------------------

  class << self
    # Same as Date.new.
    def civil(year = -4712, month = 1, day = 1, start = ITALY)
      civil_date(year, month, day, validated_start(start), true)
    end

    private def civil_date(year, month, day, start, keep_fraction)
      if Integer === year && Integer === month && Integer === day &&
         month >= 1 && month <= 12 && day >= 1 && day <= 28
        # Days 1..28 exist in every month of both the Julian and Gregorian
        # calendars, so such a date can only be invalid if it falls in the gap
        # skipped at the calendar reform (gregorian jd < start <= julian jd).
        # Inline civil_to_jd so the reform gap can be detected without a second
        # pass: keep both the Gregorian and Julian Julian Day numbers.
        yy = month <= 2 ? year - 1 : year
        gjd_base = (1461 * (yy + 4716)) / 4 + GJD_MONTH_OFFSET[month] + day
        a = yy / 100
        gjd = gjd_base - 1524 + 2 - a + a / 4
        if gjd >= start
          # month/day are in the 1..12 / 1..28 fast-path range, so year, month
          # and day are already the final civil fields; cache them directly.
          return new_from_jd(gjd, start, year, month, day)
        else
          jjd = gjd_base - 1524
          return new_from_jd(jjd, start, year, month, day) if jjd < start
          # gjd < start <= jjd: date falls in the reform gap; fall through to
          # civil_fallback, which raises "invalid date".
        end
      end
      civil_fallback(year, month, day, start, keep_fraction)
    end

    # call-seq:
    #   Date.new(year = -4712, month = 1, mday = 1, start = Date::ITALY) -> date
    #
    # Returns a new \Date object constructed from the given arguments:
    #
    #   Date.new(2022).to_s        # => "2022-01-01"
    #   Date.new(2022, 2).to_s     # => "2022-02-01"
    #   Date.new(2022, 2, 4).to_s  # => "2022-02-04"
    #
    # Argument +month+ should be in range (1..12) or range (-12..-1);
    # when the argument is negative, counts backward from the end of the year:
    #
    #   Date.new(2022, -11, 4).to_s # => "2022-02-04"
    #
    # Argument +mday+ should be in range (1..n) or range (-n..-1)
    # where +n+ is the number of days in the month;
    # when the argument is negative, counts backward from the end of the month.
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd.
    def new(year = -4712, month = 1, day = 1, start = ITALY)
      civil_date(year, month, day, validated_start(start), false)
    end

    # call-seq:
    #   Date.valid_civil?(year, month, mday, start = Date::ITALY) -> true or false
    #
    # Returns +true+ if the arguments define a valid ordinal date,
    # +false+ otherwise:
    #
    #   Date.valid_date?(2001, 2, 3)  # => true
    #   Date.valid_date?(2001, 2, 29) # => false
    #   Date.valid_date?(2001, 2, -1) # => true
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd, Date.new.
    def valid_civil?(year, month, day, start = ITALY)
      return false unless year.is_a?(Numeric) && month.is_a?(Numeric) && day.is_a?(Numeric)
      !!internal_valid_civil?(year, month, day, predicate_start(start, year))
    end

    def valid_date?(year, month, day, start = ITALY)
      return false unless year.is_a?(Numeric) && month.is_a?(Numeric) && day.is_a?(Numeric)
      !!internal_valid_civil?(year, month, day, predicate_start(start, year))
    end

    # call-seq:
    #   Date.jd(jd = 0, start = Date::ITALY) -> date
    #
    # Returns a new \Date object formed from the arguments:
    #
    #   Date.jd(2451944).to_s # => "2001-02-03"
    #   Date.jd(2451945).to_s # => "2001-02-04"
    #   Date.jd(0).to_s       # => "-4712-01-01"
    #
    # The returned date is:
    #
    # - Gregorian, if the argument is greater than or equal to +start+:
    #
    #     Date::ITALY                         # => 2299161
    #     Date.jd(Date::ITALY).gregorian?     # => true
    #     Date.jd(Date::ITALY + 1).gregorian? # => true
    #
    # - Julian, otherwise
    #
    #     Date.jd(Date::ITALY - 1).julian?    # => true
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.new.
    def jd(jd = 0, start = ITALY)
      float = jd.is_a?(Float)
      jd, fraction = split_fractional_day(jd, "jd")
      start = validated_start(start)
      obj = allocate
      obj.__send__(:initialize, jd, start)
      return obj unless fraction
      date = obj.__send__(:_plus_fraction, fraction)
      date.__send__(:_from_float, float)
      date
    end

    # call-seq:
    #   Date.valid_jd?(jd, start = Date::ITALY) -> true
    #
    # Implemented for compatibility;
    # returns +true+ unless +jd+ is invalid (i.e., not a Numeric).
    #
    #   Date.valid_jd?(2451944) # => true
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd.
    def valid_jd?(jd, start = ITALY)
      return false unless jd.is_a?(Numeric)
      validated_start(start)
      true
    end

    # call-seq:
    #   Date.gregorian_leap?(year) -> true or false
    #
    # Returns +true+ if the given year is a leap year
    # in the {proleptic Gregorian calendar}[https://en.wikipedia.org/wiki/Proleptic_Gregorian_calendar], +false+ otherwise:
    #
    #   Date.gregorian_leap?(2000) # => true
    #   Date.gregorian_leap?(2001) # => false
    #
    # Related: Date.julian_leap?.
    def gregorian_leap?(year)
      internal_gregorian_leap?(whole_year(year))
    end
    alias_method :leap?, :gregorian_leap?

    # call-seq:
    #   Date.julian_leap?(year) -> true or false
    #
    # Returns +true+ if the given year is a leap year
    # in the {proleptic Julian calendar}[https://en.wikipedia.org/wiki/Proleptic_Julian_calendar], +false+ otherwise:
    #
    #   Date.julian_leap?(1900) # => true
    #   Date.julian_leap?(1901) # => false
    #
    # Related: Date.gregorian_leap?.
    def julian_leap?(year)
      internal_julian_leap?(whole_year(year))
    end

    # call-seq:
    #   Date.ordinal(year = -4712, yday = 1, start = Date::ITALY) -> date
    #
    # Returns a new \Date object formed fom the arguments.
    #
    # With no arguments, returns the date for January 1, -4712:
    #
    #   Date.ordinal.to_s # => "-4712-01-01"
    #
    # With argument +year+, returns the date for January 1 of that year:
    #
    #   Date.ordinal(2001).to_s  # => "2001-01-01"
    #   Date.ordinal(-2001).to_s # => "-2001-01-01"
    #
    # With positive argument +yday+ == +n+,
    # returns the date for the +nth+ day of the given year:
    #
    #   Date.ordinal(2001, 14).to_s # => "2001-01-14"
    #
    # With negative argument +yday+, counts backward from the end of the year:
    #
    #   Date.ordinal(2001, -14).to_s # => "2001-12-18"
    #
    # Raises an exception if +yday+ is zero or out of range.
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd, Date.new.
    def ordinal(year = -4712, yday = 1, start = ITALY)
      start = validated_start(start)
      if Integer === year && Integer === yday && yday >= 1 && yday <= 365
        jd1 = civil_to_jd(year, 1, 1, start)
        jd = jd1 + yday - 1
        # Guard against the shortened reform year (fewer than 365 days), where
        # some ydays <= 365 do not exist: the day must still precede next Jan 1.
        if jd < civil_to_jd(year + 1, 1, 1, start)
          return new_from_jd(jd, start)
        end
      end
      float = yday.is_a?(Float)
      yday, fraction = split_fractional_day(yday, "yday")
      year = convert_numeric_to_int(year, "year")
      jd = internal_valid_ordinal?(year, yday, start)
      raise Date::Error, "invalid date" unless jd
      date = new_from_jd(jd, start)
      return date unless fraction
      date = date.__send__(:_plus_fraction, fraction)
      date.__send__(:_from_float, float)
      date
    end

    # call-seq:
    #   Date.valid_ordinal?(year, yday, start = Date::ITALY) -> true or false
    #
    # Returns +true+ if the arguments define a valid ordinal date,
    # +false+ otherwise:
    #
    #   Date.valid_ordinal?(2001, 34)  # => true
    #   Date.valid_ordinal?(2001, 366) # => false
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd, Date.ordinal.
    def valid_ordinal?(year, day, start = ITALY)
      return false unless year.is_a?(Numeric) && day.is_a?(Numeric)
      !!internal_valid_ordinal?(year, day, predicate_start(start, year))
    end

    # call-seq:
    #   Date.commercial(cwyear = -4712, cweek = 1, cwday = 1, start = Date::ITALY) -> date
    #
    # Returns a new \Date object constructed from the arguments.
    #
    # Argument +cwyear+ gives the year, and should be an integer.
    #
    # Argument +cweek+ gives the index of the week within the year,
    # and should be in range (1..53) or (-53..-1);
    # in some years, 53 or -53 will be out-of-range;
    # if negative, counts backward from the end of the year:
    #
    #   Date.commercial(2022, 1, 1).to_s  # => "2022-01-03"
    #   Date.commercial(2022, 52, 1).to_s # => "2022-12-26"
    #
    # Argument +cwday+ gives the indes of the weekday within the week,
    # and should be in range (1..7) or (-7..-1);
    # 1 or -7 is Monday;
    # if negative, counts backward from the end of the week:
    #
    #   Date.commercial(2022, 1, 1).to_s  # => "2022-01-03"
    #   Date.commercial(2022, 1, -7).to_s # => "2022-01-03"
    #
    # When +cweek+ is 1:
    #
    # - If January 1 is a Friday, Saturday, or Sunday,
    #   the first week begins in the week after:
    #
    #     Date::ABBR_DAYNAMES[Date.new(2023, 1, 1).wday] # => "Sun"
    #     Date.commercial(2023, 1, 1).to_s # => "2023-01-02"
    #     Date.commercial(2023, 1, 7).to_s # => "2023-01-08"
    #
    # - Otherwise, the first week is the week of January 1,
    #   which may mean some of the days fall on the year before:
    #
    #     Date::ABBR_DAYNAMES[Date.new(2020, 1, 1).wday] # => "Wed"
    #     Date.commercial(2020, 1, 1).to_s # => "2019-12-30"
    #     Date.commercial(2020, 1, 7).to_s # => "2020-01-05"
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd, Date.new, Date.ordinal.
    def commercial(cwyear = -4712, cweek = 1, cwday = 1, start = ITALY)
      start = validated_start(start)
      if Integer === cwyear && Integer === cweek && Integer === cwday &&
         cweek >= 1 && cweek <= 52 && cwday >= 1 && cwday <= 7
        # ISO 8601: every normal year has at least 52 weeks, but the
        # calendar-reform year is shorter; confirm the day precedes the start of
        # the next commercial year before trusting the fast path.
        jd = commercial_to_jd(cwyear, cweek, cwday, start)
        return new_from_jd(jd, start) if jd < commercial_to_jd(cwyear + 1, 1, 1, start)
      end
      float = cwday.is_a?(Float)
      cwday, fraction = split_fractional_day(cwday, "cwday")
      cweek  = convert_numeric_to_int(cweek, "cweek")
      cwyear = convert_numeric_to_int(cwyear, "year")
      jd = internal_valid_commercial?(cwyear, cweek, cwday, start)
      raise Date::Error, "invalid date" unless jd
      date = new_from_jd(jd, start)
      return date unless fraction
      date = date.__send__(:_plus_fraction, fraction)
      date.__send__(:_from_float, float)
      date
    end

    # call-seq:
    #   Date.valid_commercial?(cwyear, cweek, cwday, start = Date::ITALY) -> true or false
    #
    # Returns +true+ if the arguments define a valid commercial date,
    # +false+ otherwise:
    #
    #   Date.valid_commercial?(2001, 5, 6) # => true
    #   Date.valid_commercial?(2001, 5, 8) # => false
    #
    # See Date.commercial.
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    # Related: Date.jd, Date.commercial.
    def valid_commercial?(year, week, day, start = ITALY)
      return false unless year.is_a?(Numeric) && week.is_a?(Numeric) && day.is_a?(Numeric)
      !!internal_valid_commercial?(year, week, day, predicate_start(start, year))
    end

    # call-seq:
    #   Date.today(start = Date::ITALY) -> date
    #
    # Returns a new \Date object constructed from the present date:
    #
    #   Date.today.to_s # => "2022-07-06"
    #
    # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
    #
    def today(start = ITALY)
      start = validated_start(start)
      t = Time.now
      jd = civil_to_jd(t.year, t.mon, t.mday, start)
      new_from_jd(jd, start)
    end

    # :nodoc:
    def _load(s)
      a = Marshal.load(s)
      raise TypeError, "expected an array" unless Array === a
      obj = allocate
      obj.__send__(:_init_marshal_defaults)
      obj.marshal_load(a)
      obj
    end

    private

    # The year a leap year predicate asks about: a fraction goes down to the
    # year it is in.
    def whole_year(year)
      return year if Integer === year
      raise TypeError, "invalid year (not numeric)" unless Numeric === year
      year.floor
    end

    # A start is read as NUM2DBL reads it, which names these on its own.
    def start_operand(start)
      case start
      when String then raise TypeError, "no implicit conversion to float from string"
      when nil    then raise TypeError, "no implicit conversion to float from nil"
      when true   then raise TypeError, "no implicit conversion to float from true"
      when false  then raise TypeError, "no implicit conversion to float from false"
      end
      start
    end

    def validated_start(start)
      sg = Float(start_operand(start))
      return sg if sg.infinite? || (sg >= 2298874 && sg <= 2426355)

      warn("invalid start is ignored", uplevel: 2) if $VERBOSE
      2299161.0
    end

    # The start a valid_* predicate uses: an invalid start is ignored with the
    # warning, and the year decides the calendar as date_core.c guess_style does
    # (Julian before 1582, proleptic Gregorian after).
    def predicate_start(start, year)
      sg = Float(start_operand(start))
      return sg if sg.infinite? || (sg >= 2298874 && sg <= 2426355)

      warn("invalid start is ignored", uplevel: 2) if $VERBOSE
      if Integer === year && year.abs < 4611686018427387904
        year < 1582 ? Float::INFINITY : -Float::INFINITY
      else
        year > 0 ? -Float::INFINITY : Float::INFINITY
      end
    end

    # Convert a Numeric argument to an Integer. Rejects non-Numeric input up
    # front: a bare Integer() conversion would coerce numeric-looking strings
    # such as "0xa", so require a Numeric here and raise TypeError otherwise.
    def convert_numeric_to_int(obj, field)
      unless Numeric === obj
        raise TypeError, "invalid #{field} (not numeric)"
      end
      Integer(obj)
    end

    def split_fractional_day(day, field)
      return [day, nil] if Integer === day
      raise TypeError, "invalid #{field} (not numeric)" unless Numeric === day
      if Float === day
        whole = day.floor
        nanos = float_fraction_nanos(day - whole)
        return [whole, Rational(1)] if nanos >= 86_400_000_000_000
        return [whole, nanos == 0 ? nil : Rational(nanos, 86_400_000_000_000)]
      end
      rational = day.to_r
      whole = rational.floor
      fraction = rational - whole
      [whole, fraction.zero? ? nil : fraction]
    end

    # The whole nanoseconds of the day for the Float fraction fr (0 <= fr < 1),
    # as the C extension computes them: the seconds in a Float, then the
    # nanoseconds of the remainder rounded half away from zero.
    def float_fraction_nanos(fr)
      secs = fr * 86400.0
      whole = secs.floor
      whole * 1_000_000_000 + ((secs - whole) * 1e9).round
    end

    # A Rational near a day number with a fraction of a day, for one that a
    # Rational of 64 bits does not hold: to 2**-40 of a day at the days of today.
    def near_rational(days, fraction)
      scale = 1 << (61 - (days.abs + 2).bit_length).clamp(0, 40)
      Rational(days * scale + (fraction * scale).round, scale)
    end

    def civil_fallback(year, month, day, start, keep_fraction)
      float = day.is_a?(Float)
      day, fraction = split_fractional_day(day, "day")
      month = convert_numeric_to_int(month, "month")
      year  = convert_numeric_to_int(year, "year")
      jd = internal_valid_civil?(year, month, day, start)
      raise Date::Error, "invalid date" unless jd
      date = new_from_jd(jd, start)
      if fraction && keep_fraction
        date = date.__send__(:_plus_fraction, fraction)
        date.__send__(:_from_float, float)
      end
      date
    end

    # ---------------------------------------------------------------------------
    # Internal calendar arithmetic (pure Ruby, no C dependency)
    # ---------------------------------------------------------------------------

    # Gregorian leap year?
    def internal_gregorian_leap?(y)
      (y % 4 == 0 && y % 100 != 0) || y % 400 == 0
    end

    # Julian leap year?
    def internal_julian_leap?(y)
      y % 4 == 0
    end

    def days_in_month_gregorian(y, m)
      if m == 2 && internal_gregorian_leap?(y)
        29
      else
        DAYS_IN_MONTH_GREGORIAN[m]
      end
    end

    # Days in month for Julian calendar.
    def days_in_month_julian(y, m)
      if m == 2 && internal_julian_leap?(y)
        29
      else
        DAYS_IN_MONTH_GREGORIAN[m]
      end
    end

    # Gregorian civil (year, month, day) -> Julian Day Number
    def gregorian_to_jd(y, m, d)
      if m <= 2
        y -= 1
        m += 12
      end
      a = y / 100
      b = 2 - a + a / 4
      (1461 * (y + 4716)) / 4 + (306001 * (m + 1)) / 10000 + d + b - 1524
    end

    # Julian civil (year, month, day) -> Julian Day Number
    def julian_to_jd(y, m, d)
      if m <= 2
        y -= 1
        m += 12
      end
      (1461 * (y + 4716)) / 4 + (306001 * (m + 1)) / 10000 + d - 1524
    end

    # Civil (year, month, day) -> JD, respecting start (cutover).
    # Uses a unified formula: gjd >= sg -> Gregorian JD, else Julian JD.
    # Works for all sg values: Float::INFINITY (always Julian),
    # -Float::INFINITY (always Gregorian), or integer cutover JD.
    def civil_to_jd(y, m, d, sg)
      offset = GJD_MONTH_OFFSET[m]
      y -= 1 if m <= 2
      gjd_base = (1461 * (y + 4716)) / 4 + offset + d
      a = y / 100
      gjd = gjd_base - 1524 + 2 - a + a / 4
      gjd >= sg ? gjd : gjd_base - 1524
    end

    # Gregorian JD -> (year, month, day)
    def jd_to_gregorian(jd)
      a = jd + 32044
      b = (4 * a + 3).div(146097)
      c = a - (146097 * b).div(4)
      d = (4 * c + 3).div(1461)
      e = c - (1461 * d).div(4)
      m = (5 * e + 2).div(153)
      day  = e - (153 * m + 2).div(5) + 1
      mon  = m + 3 - 12 * m.div(10)
      year = 100 * b + d - 4800 + m.div(10)
      [year, mon, day]
    end

    # Julian JD -> (year, month, day)
    def jd_to_julian(jd)
      c = jd + 32082
      d = (4 * c + 3).div(1461)
      e = c - (1461 * d).div(4)
      m = (5 * e + 2).div(153)
      day  = e - (153 * m + 2).div(5) + 1
      mon  = m + 3 - 12 * m.div(10)
      year = d - 4800 + m.div(10)
      [year, mon, day]
    end

    # JD -> (year, month, day), respecting start (cutover).
    def jd_to_civil(jd, sg)
      if sg == Float::INFINITY
        jd_to_julian(jd)
      elsif sg == -Float::INFINITY || jd >= sg
        jd_to_gregorian(jd)
      else
        jd_to_julian(jd)
      end
    end

    # Ordinal (year, day-of-year) -> JD
    def ordinal_to_jd(y, d, sg)
      civil_to_jd(y, 1, 1, sg) + d - 1
    end

    # JD -> (year, day-of-year)
    def jd_to_ordinal(jd, sg)
      y, = jd_to_civil(jd, sg)
      jd_jan1 = civil_to_jd(y, 1, 1, sg)
      [y, jd - jd_jan1 + 1]
    end

    # Commercial (ISO week: cwyear, cweek, cwday) -> JD
    def commercial_to_jd(y, w, d, sg = -Float::INFINITY)
      # Jan 4 is always in week 1 (ISO 8601)
      jd_jan4 = civil_to_jd(y, 1, 4, sg)
      # Monday of week 1
      wday_jan4 = (jd_jan4 + 1) % 7  # 0=Sun
      iso_wday_jan4 = wday_jan4 == 0 ? 7 : wday_jan4
      mon_wk1 = jd_jan4 - (iso_wday_jan4 - 1)
      mon_wk1 + (w - 1) * 7 + (d - 1)
    end

    # JD -> (cwyear, cweek, cwday)
    def jd_to_commercial(jd, sg = -Float::INFINITY)
      wday = (jd + 1) % 7          # 0=Sun
      cwday = wday == 0 ? 7 : wday # 1=Mon..7=Sun
      # Thursday of the same ISO week
      thursday = jd + (4 - cwday)
      y, = thursday >= sg ? jd_to_gregorian(thursday) : jd_to_julian(thursday)
      jd_jan4 = civil_to_jd(y, 1, 4, sg)
      wday_jan4 = (jd_jan4 + 1) % 7
      iso_wday_jan4 = wday_jan4 == 0 ? 7 : wday_jan4
      mon_wk1 = jd_jan4 - (iso_wday_jan4 - 1)
      cweek = (jd - mon_wk1) / 7 + 1
      [y, cweek, cwday]
    end

    # ---------------------------------------------------------------------------
    # Validation helpers
    # ---------------------------------------------------------------------------

    def internal_valid_jd?(jd, _sg)
      jd.is_a?(Numeric) ? jd.to_i : nil
    end

    def internal_valid_civil?(y, m, d, sg)
      return nil unless y.is_a?(Numeric) && m.is_a?(Numeric) && d.is_a?(Numeric)
      y = y.to_i
      m = m.to_i
      d = d.to_i
      # Handle negative month
      m += 13 if m < 0
      return nil if m < 1 || m > 12

      if d < 0
        return nil if d < -31
        last = 31
        while last > 0
          jd = internal_valid_civil?(y, m, last, sg)
          if jd
            jd += d + 1
            year, month, = jd_to_civil(jd, sg)
            return year == y && month == m ? jd : nil
          end
          last -= 1
        end
        return nil
      end

      if sg == Float::INFINITY
        # Proleptic Julian calendar.
        dim = days_in_month_julian(y, m)
        return nil if d < 1 || d > dim
        return julian_to_jd(y, m, d)
      end

      # Gregorian reckoning: valid for GREGORIAN and for the post-reform side of
      # a finite cutover. Days skipped by the reform have a Gregorian JD before
      # the cutover (gjd < sg) and are rejected here, then handled below.
      gdim = days_in_month_gregorian(y, m)
      if d >= 1 && d <= gdim
        gjd = gregorian_to_jd(y, m, d)
        return gjd if gjd >= sg
      end
      return nil if sg == -Float::INFINITY

      # Pre-reform (Julian) side. This also accepts Julian-only leap days such as
      # 1500-02-29 under ITALY. A day skipped by the reform has jjd >= sg.
      jdim = days_in_month_julian(y, m)
      return nil if d < 1 || d > jdim
      jjd = julian_to_jd(y, m, d)
      jjd < sg ? jjd : nil
    end

    def internal_valid_ordinal?(y, yday, sg)
      return nil unless y.is_a?(Numeric) && yday.is_a?(Numeric)
      y = y.to_i
      yday = yday.to_i
      # The difference of the two Jan 1 Julian Day numbers is the true length of
      # the year under this cutover, including the shortened reform year. Ordinal
      # days are continuous from Jan 1, so a bounds check is sufficient.
      jd_jan1 = civil_to_jd(y, 1, 1, sg)
      diy = civil_to_jd(y + 1, 1, 1, sg) - jd_jan1
      yday += diy + 1 if yday < 0
      return nil if yday < 1 || yday > diy
      jd_jan1 + yday - 1
    end

    def internal_valid_commercial?(y, w, d, sg)
      return nil unless y.is_a?(Numeric) && w.is_a?(Numeric) && d.is_a?(Numeric)
      y = y.to_i
      w = w.to_i
      d = d.to_i
      # ISO cwday: 1=Mon..7=Sun
      d += 8 if d < 0
      return nil if d < 1 || d > 7
      # Weeks in year: Dec 28 is always in the last ISO week
      jd_dec28 = civil_to_jd(y, 12, 28, sg)
      _, max_week, = jd_to_commercial(jd_dec28, sg)
      w += max_week + 1 if w < 0
      return nil if w < 1 || w > max_week
      commercial_to_jd(y, w, d, sg)
    end

    # ---------------------------------------------------------------------------
    # Internal object factory
    # ---------------------------------------------------------------------------

    # Build a Date from a Julian Day Number and start. When the civil fields
    # are already known (e.g. the Date.new fast path), pass them so the new
    # instance can cache them instead of recomputing from the Julian Day.
    # df: the day fraction a Date carries, as the C extension's does.
    def new_from_jd(jd, sg, year = nil, month = nil, day = nil, df = nil)
      obj = allocate
      obj.__send__(:initialize, jd, sg, year, month, day, df)
      obj
    end

  end

  # ---------------------------------------------------------------------------
  # Instance methods - basic attributes
  # ---------------------------------------------------------------------------

  # call-seq:
  #   year -> integer
  #
  # Returns the year:
  #
  #   Date.new(2001, 2, 3).year    # => 2001
  #   (Date.new(1, 1, 1) - 1).year # => 0
  #
  def year
    internal_civil unless @__sp_year
    @__sp_year
  end

  # call-seq:
  #   mon -> integer
  #
  # Returns the month in range (1..12):
  #
  #   Date.new(2001, 2, 3).mon # => 2
  #
  def month
    internal_civil unless @__sp_year
    @__sp_month
  end
  alias mon month

  # call-seq:
  #   mday -> integer
  #
  # Returns the day of the month in range (1..31):
  #
  #   Date.new(2001, 2, 3).mday # => 3
  #
  def day
    internal_civil unless @__sp_year
    @__sp_day
  end
  alias mday day

  # call-seq:
  #    d.jd  ->  integer
  #
  # Returns the Julian day number.  This is a whole number, which is
  # adjusted by the offset as the local time.
  #
  #    DateTime.new(2001,2,3,4,5,6,'+7').jd	#=> 2451944
  #    DateTime.new(2001,2,3,4,5,6,'-7').jd	#=> 2451944
  def jd
    @__sp_jd
  end

  # call-seq:
  #   start -> float
  #
  # Returns the Julian start date for calendar reform;
  # if not an infinity, the returned value is suitable
  # for passing to Date#jd:
  #
  #   d = Date.new(2001, 2, 3, Date::ITALY)
  #   s = d.start     # => 2299161.0
  #   Date.jd(s).to_s # => "1582-10-15"
  #
  #   d = Date.new(2001, 2, 3, Date::ENGLAND)
  #   s = d.start     # => 2361222.0
  #   Date.jd(s).to_s # => "1752-09-14"
  #
  #   Date.new(2001, 2, 3, Date::GREGORIAN).start # => -Infinity
  #   Date.new(2001, 2, 3, Date::JULIAN).start    # => Infinity
  #
  # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
  #
  def start
    @__sp_start
  end

  # call-seq:
  #    d.ajd  ->  rational
  #
  # Returns the astronomical Julian day number.  This is a fractional
  # number, which is not adjusted by the offset.
  #
  #    DateTime.new(2001,2,3,4,5,6,'+7').ajd	#=> (11769328217/4800)
  #    DateTime.new(2001,2,2,14,5,6,'-7').ajd	#=> (11769328217/4800)
  def ajd
    exact = exact_ajd
    # whole only at a noon, where the C extension answers an Integer
    exact.denominator == 1 ? exact.numerator : exact
  end

  private def exact_ajd
    Rational(@__sp_jd * 2 - 1, 2) + day_fraction
  rescue RangeError
    raise unless @__sp_from_float
    self.class.__send__(:near_rational, @__sp_jd, day_fraction.to_f - 0.5)
  end

  # Notes that a Float gave the fraction of the day: it is one of nanoseconds,
  # and a Rational that has no room for it with the day number is a near one,
  # where that of an exact fraction raises RangeError.
  private def _from_float(float)
    @__sp_from_float = true if float
  end

  private def _float? = @__sp_from_float

  # Marshal has no place for the note in CRuby's format. Where a Rational has no
  # room for the fraction with a day number of today, the nanoseconds of a noted
  # date are dumped as a Rational, which CRuby reads as the Integer.
  private def _dumped_nanos(nanos)
    nanos = nanos.numerator if nanos.denominator == 1
    return nanos unless @__sp_from_float && nanos.is_a?(Integer)
    begin
      _utc_fraction + @__sp_jd.abs + 4_000_000
      nanos
    rescue RangeError
      Rational(nanos, 1)
    end
  end

  private def _loaded_nanos(nanos)
    _from_float(nanos.is_a?(Rational) && nanos.denominator == 1)
  end

  # call-seq:
  #    d.amjd  ->  rational
  #
  # Returns the astronomical modified Julian day number.  This is
  # a fractional number, which is not adjusted by the offset.
  #
  #    DateTime.new(2001,2,3,4,5,6,'+7').amjd	#=> (249325817/4800)
  #    DateTime.new(2001,2,2,14,5,6,'-7').amjd	#=> (249325817/4800)
  def amjd
    exact_ajd - Rational(4800001, 2)
  rescue RangeError
    raise unless @__sp_from_float
    self.class.__send__(:near_rational, utc_parts[0] - 2400001, _utc_time)
  end

  # call-seq:
  #    d.mjd  ->  integer
  #
  # Returns the modified Julian day number.  This is a whole number,
  # which is adjusted by the offset as the local time.
  #
  #    DateTime.new(2001,2,3,4,5,6,'+7').mjd	#=> 51943
  #    DateTime.new(2001,2,3,4,5,6,'-7').mjd	#=> 51943
  def mjd
    @__sp_jd - 2400001
  end

  # call-seq:
  #   ld -> integer
  #
  # Returns the
  # {Lilian day number}[https://en.wikipedia.org/wiki/Lilian_date],
  # which is the number of days since the beginning of the Gregorian
  # calendar, October 15, 1582.
  #
  #   Date.new(2001, 2, 3).ld # => 152784
  #
  def ld
    @__sp_jd - 2299160
  end

  # call-seq:
  #   yday -> integer
  #
  # Returns the day of the year, in range (1..366):
  #
  #   Date.new(2001, 2, 3).yday # => 34
  #
  def yday
    internal_civil unless @__sp_year
    jd_jan1 = self.class.__send__(:civil_to_jd, @__sp_year, 1, 1, @__sp_start)
    @__sp_jd - jd_jan1 + 1
  end

  # call-seq:
  #   wday -> integer
  #
  # Returns the day of week in range (0..6); Sunday is 0:
  #
  #   Date.new(2001, 2, 3).wday # => 6
  #
  def wday
    (@__sp_jd + 1) % 7
  end

  # call-seq:
  #   cwday -> integer
  #
  # Returns the commercial-date weekday index for +self+
  # (see Date.commercial);
  # 1 is Monday:
  #
  #   Date.new(2001, 2, 3).cwday # => 6
  #
  def cwday
    w = wday
    w == 0 ? 7 : w
  end

  # call-seq:
  #   cweek -> integer
  #
  # Returns commercial-date week index for +self+
  # (see Date.commercial):
  #
  #   Date.new(2001, 2, 3).cweek # => 5
  #
  def cweek
    compute_commercial[1]
  end

  # call-seq:
  #   cwyear -> integer
  #
  # Returns commercial-date year for +self+
  # (see Date.commercial):
  #
  #   Date.new(2001, 2, 3).cwyear # => 2001
  #   Date.new(2000, 1, 1).cwyear # => 1999
  #
  def cwyear
    compute_commercial[0]
  end

  # call-seq:
  #   day_fraction -> rational
  #
  # Returns the fractional part of the day in range (Rational(0, 1)...Rational(1, 1)):
  #
  #   DateTime.new(2001,2,3,12).day_fraction # => (1/2)
  #
  def day_fraction
    # C returns Integer 0 (INT2FIX(0)) for a simple Date without a fraction,
    # and a Rational only when a day fraction is present.
    @__sp_day_fraction || 0
  end

  # call-seq:
  #   leap? -> true or false
  #
  # Returns +true+ if the year is a leap year, +false+ otherwise:
  #
  #   Date.new(2000).leap? # => true
  #   Date.new(2001).leap? # => false
  #
  def leap?
    internal_civil unless @__sp_year
    if @__sp_jd < @__sp_start  # julian?
      @__sp_year % 4 == 0
    else
      (@__sp_year % 4 == 0 && @__sp_year % 100 != 0) || @__sp_year % 400 == 0
    end
  end

  # call-seq:
  #   gregorian? -> true or false
  #
  # Returns +true+ if the date is on or after
  # the date of calendar reform, +false+ otherwise:
  #
  #   Date.new(1582, 10, 15).gregorian?       # => true
  #   (Date.new(1582, 10, 15) - 1).gregorian? # => false
  #
  def gregorian?
    jd >= @__sp_start
  end

  # call-seq:
  #   d.julian? -> true or false
  #
  # Returns +true+ if the date is before the date of calendar reform,
  # +false+ otherwise:
  #
  #   (Date.new(1582, 10, 15) - 1).julian? # => true
  #   Date.new(1582, 10, 15).julian?       # => false
  #
  def julian?
    !gregorian?
  end

  # call-seq:
  #   new_start(start = Date::ITALY]) -> new_date
  #
  # Returns a copy of +self+ with the given +start+ value:
  #
  #   d0 = Date.new(2000, 2, 3)
  #   d0.julian? # => false
  #   d1 = d0.new_start(Date::JULIAN)
  #   d1.julian? # => true
  #
  # See argument {start}[rdoc-ref:language/calendars.rdoc@Argument+start].
  #
  def new_start(start = ITALY)
    obj = self.class.allocate
    # Store the cutover as a Float so #start/#hash/marshal stay consistent
    # (see #initialize).
    obj.set_jd_start(@__sp_jd, self.class.__send__(:validated_start, start))
    obj.__send__(:set_day_fraction, @__sp_day_fraction)
    obj.__send__(:_from_float, @__sp_from_float)
    obj
  end

  # call-seq:
  #   gregorian -> new_date
  #
  # Equivalent to Date#new_start with argument Date::GREGORIAN.
  def gregorian
    new_start(GREGORIAN)
  end

  # call-seq:
  #   italy -> new_date
  #
  # Equivalent to Date#new_start with argument Date::ITALY.
  #
  def italy
    new_start(ITALY)
  end

  # call-seq:
  #   england -> new_date
  #
  # Equivalent to Date#new_start with argument Date::ENGLAND.
  def england
    new_start(ENGLAND)
  end

  # call-seq:
  #   julian -> new_date
  #
  # Equivalent to Date#new_start with argument Date::JULIAN.
  def julian
    new_start(JULIAN)
  end

  # call-seq:
  #   sunday? -> true or false
  #
  # Returns +true+ if +self+ is a Sunday, +false+ otherwise.
  def sunday?
    wday == 0
  end
  # call-seq:
  #   monday? -> true or false
  #
  # Returns +true+ if +self+ is a Monday, +false+ otherwise.
  def monday?
    wday == 1
  end
  # call-seq:
  #   tuesday? -> true or false
  #
  # Returns +true+ if +self+ is a Tuesday, +false+ otherwise.
  def tuesday?
    wday == 2
  end
  # call-seq:
  #   wednesday? -> true or false
  #
  # Returns +true+ if +self+ is a Wednesday, +false+ otherwise.
  def wednesday?
    wday == 3
  end
  # call-seq:
  #   thursday? -> true or false
  #
  # Returns +true+ if +self+ is a Thursday, +false+ otherwise.
  def thursday?
    wday == 4
  end
  # call-seq:
  #   friday? -> true or false
  #
  # Returns +true+ if +self+ is a Friday, +false+ otherwise.
  def friday?
    wday == 5
  end
  # call-seq:
  #   saturday? -> true or false
  #
  # Returns +true+ if +self+ is a Saturday, +false+ otherwise.
  def saturday?
    wday == 6
  end

  # ---------------------------------------------------------------------------
  # Comparison
  # ---------------------------------------------------------------------------

  # call-seq:
  #   self <=> other  -> -1, 0, 1 or nil
  #
  # Compares +self+ and +other+, returning:
  #
  # - <tt>-1</tt> if +other+ is larger.
  # - <tt>0</tt> if the two are equal.
  # - <tt>1</tt> if +other+ is smaller.
  # - +nil+ if the two are incomparable.
  #
  # Argument +other+ may be:
  #
  # - Another \Date object:
  #
  #     d = Date.new(2022, 7, 27) # => #<Date: 2022-07-27 ((2459788j,0s,0n),+0s,2299161j)>
  #     prev_date = d.prev_day    # => #<Date: 2022-07-26 ((2459787j,0s,0n),+0s,2299161j)>
  #     next_date = d.next_day    # => #<Date: 2022-07-28 ((2459789j,0s,0n),+0s,2299161j)>
  #     d <=> next_date           # => -1
  #     d <=> d                   # => 0
  #     d <=> prev_date           # => 1
  #
  # - A DateTime object:
  #
  #     d <=> DateTime.new(2022, 7, 26) # => 1
  #     d <=> DateTime.new(2022, 7, 27) # => 0
  #     d <=> DateTime.new(2022, 7, 28) # => -1
  #
  # - A numeric (compares <tt>self.ajd</tt> to +other+):
  #
  #     d <=> 2459788 # => -1
  #     d <=> 2459787 # => 1
  #     d <=> 2459786 # => 1
  #     d <=> d.ajd   # => 0
  #
  # - Any other object:
  #
  #     d <=> Object.new # => nil
  #
  def <=>(other)
    case other
    when Date
      utc_parts <=> other.__send__(:utc_parts)
    when Numeric
      cmp = exact_ajd <=> other
      cmp <=> 0 unless cmp.nil?
    else
      nil
    end
  end

  # #<, #>, #==, #<=, #>= are all provided by Comparable via #<=>; only #<=>
  # and #=== are defined explicitly.

  def eql?(other)
    other.is_a?(Date) && utc_parts == other.__send__(:utc_parts)
  end

  private def utc_parts
    seconds = day_fraction * 86400
    whole = seconds.floor
    [@__sp_jd, whole, Rational(seconds - whole)]
  end

  # The C extension's Date has the time readers too, as private methods;
  # DateTime's are public. They are 0 whatever the day fraction is.
  private def hour = 0
  private def min = 0
  private def sec = 0
  private def minute = 0
  private def second = 0

  def hash
    days, seconds, fraction = utc_parts
    # (the days in seconds do not fit a 32-bit Integer)
    [days, seconds, fraction.numerator, fraction.denominator].hash
  end

  # call-seq:
  #   self === other -> true, false, or nil.
  #
  # Returns +true+ if +self+ and +other+ represent the same date,
  # +false+ if not, +nil+ if the two are not comparable.
  #
  # Argument +other+ may be:
  #
  # - Another \Date object:
  #
  #     d = Date.new(2022, 7, 27) # => #<Date: 2022-07-27 ((2459788j,0s,0n),+0s,2299161j)>
  #     prev_date = d.prev_day    # => #<Date: 2022-07-26 ((2459787j,0s,0n),+0s,2299161j)>
  #     next_date = d.next_day    # => #<Date: 2022-07-28 ((2459789j,0s,0n),+0s,2299161j)>
  #     d === prev_date           # => false
  #     d === d                   # => true
  #     d === next_date           # => false
  #
  # - A DateTime object:
  #
  #     d === DateTime.new(2022, 7, 26) # => false
  #     d === DateTime.new(2022, 7, 27) # => true
  #     d === DateTime.new(2022, 7, 28) # => false
  #
  # - A numeric (compares <tt>self.jd</tt> to +other+):
  #
  #     d === 2459788 # => true
  #     d === 2459787 # => false
  #     d === 2459786 # => false
  #     d === d.jd    # => true
  #
  # - An object not comparable:
  #
  #     d === Object.new # => nil
  #
  def ===(other)
    case other
    when Numeric
      jd == other.to_i
    when Date
      jd == other.jd
    else
      nil
    end
  end

  # ---------------------------------------------------------------------------
  # Arithmetic
  # ---------------------------------------------------------------------------

  # call-seq:
  #    d + other  ->  date
  #
  # Returns a date object pointing +other+ days after self.  The other
  # should be a numeric value.  If the other is a fractional number,
  # assumes its precision is at most nanosecond.
  #
  #    Date.new(2001,2,3) + 1	#=> #<Date: 2001-02-04 ...>
  #    DateTime.new(2001,2,3) + Rational(1,2)
  #				#=> #<DateTime: 2001-02-03T12:00:00+00:00 ...>
  #    DateTime.new(2001,2,3) + Rational(-1,2)
  #				#=> #<DateTime: 2001-02-02T12:00:00+00:00 ...>
  #    DateTime.jd(0,12) + DateTime.new(2001,2,3).ajd
  #				#=> #<DateTime: 2001-02-03T00:00:00+00:00 ...>
  def +(other)
    case other
    when Integer
      _plus_days(other)
    when Float
      _plus_float(other)
    when Numeric
      r = other.to_r
      raise TypeError, "#{other.class} can't be coerced into Integer" unless r.is_a?(Rational)
      _plus_fraction(r)
    else
      raise TypeError, "expected numeric"
    end
  end

  # The construction behind + and -: a Date from its day number and day
  # fraction, a DateTime from its time of day as well (DateTime defines
  # these hooks for itself). CRuby has one + and one - for both classes, so
  # an alias a program takes of either in Date (activesupport's
  # plus_without_duration) names the method a DateTime runs too; these hooks
  # keep it so, where a DateTime#+ of its own would be another method.
  private def _plus_days(n)
    date = self.class.__send__(:new_from_jd, @__sp_jd + n, @__sp_start, nil, nil, nil, @__sp_day_fraction)
    date.__send__(:_from_float, true) if @__sp_from_float
    date
  end

  # A Float number of days counts to the nanosecond. It is taken exactly where
  # that does not go with the exact fraction of self.
  private def _plus_float(f)
    days = f.abs
    raise FloatDomainError, (days.nan? ? "NaN" : "Infinity") unless days.finite?
    whole = days.floor
    rest = Rational(self.class.__send__(:float_fraction_nanos, days - whole), 86_400_000_000_000)
    date = _plus_days(f < 0 ? -whole : whole)
    begin
      date = date.__send__(:_plus_fraction, f < 0 ? -rest : rest)
    rescue RangeError
      date = _plus_fraction(f.to_r)
    end
    date.__send__(:_from_float, true)
    date
  end

  # The nanoseconds of the day at the offset 0, or nil for a finer fraction.
  private def utc_nanos
    fraction = Rational(day_fraction)
    return if 86_400_000_000_000 % fraction.denominator != 0
    fraction.numerator * (86_400_000_000_000 / fraction.denominator)
  end

  # The days from other to self, where the Rational of an ajd has no room for
  # one of them.
  private def _days_from(other)
    days = utc_parts[0] - other.__send__(:utc_parts)[0]
    nanos = utc_nanos
    other_nanos = other.__send__(:utc_nanos)
    begin
      return Rational(nanos - other_nanos, 86_400_000_000_000) + days if nanos && other_nanos
      return _utc_fraction - other.__send__(:_utc_fraction) + days
    rescue RangeError
      # (too many days for the fraction)
    end
    raise RangeError, "Rational out of sp_int range" unless @__sp_from_float || other.__send__(:_float?)
    self.class.__send__(:near_rational, days, _utc_time - other.__send__(:_utc_time))
  end

  private def _utc_fraction
    _, seconds, fraction = utc_parts
    Rational(seconds, 86400) + Rational(fraction.numerator, fraction.denominator * 86400)
  end

  # The time of the day at the offset 0, as a Float fraction of a day.
  private def _utc_time
    _, seconds, fraction = utc_parts
    (seconds + fraction.to_f) / 86400.0
  end

  private def _plus_fraction(r)
    total = r + day_fraction
    days = total.floor
    frac = total - days
    date = self.class.__send__(:new_from_jd, @__sp_jd + days, @__sp_start, nil, nil, nil, frac == 0 ? nil : frac)
    date.__send__(:_from_float, true) if @__sp_from_float
    date
  end

  # call-seq:
  #    d - other  ->  date or rational
  #
  # If the other is a date object, returns a Rational
  # whose value is the difference between the two dates in days.
  # If the other is a numeric value, returns a date object
  # pointing +other+ days before self.
  # If the other is a fractional number,
  # assumes its precision is at most nanosecond.
  #
  #     Date.new(2001,2,3) - 1	#=> #<Date: 2001-02-02 ...>
  #     DateTime.new(2001,2,3) - Rational(1,2)
  #				#=> #<DateTime: 2001-02-02T12:00:00+00:00 ...>
  #     Date.new(2001,2,3) - Date.new(2001)
  #				#=> (33/1)
  #     DateTime.new(2001,2,3) - DateTime.new(2001,2,2,12)
  #				#=> (1/2)
  def -(other)
    case other
    when Date
      # one answer for Date and DateTime alike, as the C extension's one
      # method gives it: a DateTime's offset counts
      _minus_date(other)
    when Integer
      _plus_days(-other)
    when Float
      _plus_float(-other)
    when Numeric
      r = other.to_r
      raise TypeError, "#{other.class} can't be coerced into Integer" unless r.is_a?(Rational)
      _plus_fraction(-r)
    else
      raise TypeError, "expected numeric"
    end
  end

  # An ajd is near where a Float gave the fraction, and the difference can still
  # be exact.
  private def _minus_date(other)
    if @__sp_from_float || other.__send__(:_float?)
      _days_from(other)
    else
      exact_ajd - other.__send__(:exact_ajd)
    end
  end

  # call-seq:
  #   d >> n -> new_date
  #
  # Returns a new \Date object representing the date
  # +n+ months later; +n+ should be a numeric:
  #
  #   (Date.new(2001, 2, 3) >> 1).to_s  # => "2001-03-03"
  #   (Date.new(2001, 2, 3) >> -2).to_s # => "2000-12-03"
  #
  # When the same day does not exist for the new month,
  # the last day of that month is used instead:
  #
  #   (Date.new(2001, 1, 31) >> 1).to_s  # => "2001-02-28"
  #   (Date.new(2001, 1, 31) >> -4).to_s # => "2000-09-30"
  #
  # This results in the following, possibly unexpected, behaviors:
  #
  #   d0 = Date.new(2001, 1, 31)
  #   d1 = d0 >> 1 # => #<Date: 2001-02-28>
  #   d2 = d1 >> 1 # => #<Date: 2001-03-28>
  #
  #   d0 = Date.new(2001, 1, 31)
  #   d1 = d0 >> 1  # => #<Date: 2001-02-28>
  #   d2 = d1 >> -1 # => #<Date: 2001-01-28>
  #
  def >>(n)
    _plus_days(month_shifted_jd(n) - @__sp_jd)
  end

  # Julian Day number of the date +n+ months from self, clamping the day to the
  # closest earlier valid day in the target month.
  private def month_shifted_jd(n)
    internal_civil unless @__sp_year
    unless n.is_a?(Numeric)
      named = n.nil? || n == true || n == false || n.is_a?(Symbol) ? n.inspect : n.class
      raise TypeError, "#{named} can't be coerced into Integer"
    end
    m2 = @__sp_month + n.floor
    y2 = @__sp_year + (m2 - 1).div(12)
    m2 = (m2 - 1) % 12 + 1
    klass = self.class
    d2 = @__sp_day
    while d2 > 0
      jd = klass.__send__(:internal_valid_civil?, y2, m2, d2, @__sp_start)
      return jd if jd
      d2 -= 1
    end
    raise Date::Error, "invalid date"
  end

  # call-seq:
  #    d << n  ->  date
  #
  # Returns a new \Date object representing the date
  # +n+ months earlier; +n+ should be a numeric:
  #
  #   (Date.new(2001, 2, 3) << 1).to_s  # => "2001-01-03"
  #   (Date.new(2001, 2, 3) << -2).to_s # => "2001-04-03"
  #
  # When the same day does not exist for the new month,
  # the last day of that month is used instead:
  #
  #   (Date.new(2001, 3, 31) << 1).to_s  # => "2001-02-28"
  #   (Date.new(2001, 3, 31) << -6).to_s # => "2001-09-30"
  #
  # This results in the following, possibly unexpected, behaviors:
  #
  #   d0 = Date.new(2001, 3, 31)
  #   d0 << 2      # => #<Date: 2001-01-31>
  #   d0 << 1 << 1 # => #<Date: 2001-01-28>
  #
  #   d0 = Date.new(2001, 3, 31)
  #   d1 = d0 << 1  # => #<Date: 2001-02-28>
  #   d2 = d1 << -1 # => #<Date: 2001-03-28>
  #
  def <<(n)
    raise TypeError, "expected numeric" unless n.is_a?(Numeric)
    self >> -n
  end

  # call-seq:
  #   next_day(n = 1) -> new_date
  #
  # Equivalent to Date#+ with argument +n+.
  def next_day(n = 1)
    self + n
  end

  # call-seq:
  #   prev_day(n = 1) -> new_date
  #
  # Equivalent to Date#- with argument +n+.
  def prev_day(n = 1)
    self - n
  end

  # call-seq:
  #   d.next -> new_date
  #
  # Returns a new \Date object representing the following day:
  #
  #   d = Date.new(2001, 2, 3)
  #   d.to_s      # => "2001-02-03"
  #   d.next.to_s # => "2001-02-04"
  #
  def next
    self + 1
  end
  alias_method :succ, :next

  # call-seq:
  #   next_year(n = 1) -> new_date
  #
  # Equivalent to #>> with argument <tt>n * 12</tt>.
  def next_year(n = 1)
    self >> n * 12
  end

  # call-seq:
  #   prev_year(n = 1) -> new_date
  #
  # Equivalent to #<< with argument <tt>n * 12</tt>.
  def prev_year(n = 1)
    self << n * 12
  end

  # call-seq:
  #   next_month(n = 1) -> new_date
  #
  # Equivalent to #>> with argument +n+.
  def next_month(n = 1)
    self >> n
  end

  # call-seq:
  #   prev_month(n = 1) -> new_date
  #
  # Equivalent to #<< with argument +n+.
  def prev_month(n = 1)
    self << n
  end

  # call-seq:
  #   step(limit, step = 1){|date| ... } -> self
  #
  # Calls the block with specified dates;
  # returns +self+.
  #
  # - The first +date+ is +self+.
  # - Each successive +date+ is <tt>date + step</tt>,
  #   where +step+ is the numeric step size in days.
  # - The last date is the last one that is before or equal to +limit+,
  #   which should be a \Date object.
  #
  # Example:
  #
  #   limit = Date.new(2001, 12, 31)
  #   Date.new(2001).step(limit){|date| p date.to_s if date.mday == 31 }
  #
  # Output:
  #
  #   "2001-01-31"
  #   "2001-03-31"
  #   "2001-05-31"
  #   "2001-07-31"
  #   "2001-08-31"
  #   "2001-10-31"
  #   "2001-12-31"
  #
  # Returns an Enumerator if no block is given.
  def step(limit, step = 1)
    return to_enum(:step, limit, step) unless block_given?
    if Integer === step && instance_of?(Date) && limit.instance_of?(Date) && step != 0 && !@__sp_day_fraction && limit.day_fraction == 0
      limit_jd = limit.jd
      sg = @__sp_start
      # (jd is an Integer here, but a boxed one where step is boxed: Integer()
      # keeps @__sp_jd an unboxed one for every Date of the program)
      if step > 0
        jd = @__sp_jd
        while jd <= limit_jd
          obj = Date.allocate
          obj.set_jd_start(Integer(jd), sg)
          yield obj
          jd += step
        end
      else
        jd = @__sp_jd
        while jd >= limit_jd
          obj = Date.allocate
          obj.set_jd_start(Integer(jd), sg)
          yield obj
          jd += step
        end
      end
      return self
    end
    d = self
    cmp = step <=> 0
    raise ArgumentError, "comparison of #{step.class} with 0 failed" if cmp.nil?
    if cmp > 0
      while limit_order(d, limit) <= 0
        yield d
        d = d + step
      end
    elsif cmp < 0
      while limit_order(d, limit) >= 0
        yield d
        d = d + step
      end
    else
      # a step of nothing stays here until the block leaves
      yield self while true
    end
    self
  end

  private def limit_order(date, limit)
    order = date <=> limit
    raise TypeError, "no implicit conversion from nil to integer" if order.nil?
    order
  end

  # call-seq:
  #   upto(max){|date| ... } -> self
  #
  # Equivalent to #step with arguments +max+ and +1+.
  def upto(max, &block)
    return to_enum(:upto, max) unless block_given?
    if instance_of?(Date) && max.instance_of?(Date) && !@__sp_day_fraction && max.day_fraction == 0
      jd = @__sp_jd
      max_jd = max.jd
      sg = @__sp_start
      while jd <= max_jd
        obj = Date.allocate
        obj.set_jd_start(jd, sg)
        yield obj
        jd += 1
      end
      return self
    end
    step(max, 1, &block)
  end

  # call-seq:
  #   downto(min){|date| ... } -> self
  #
  # Equivalent to #step with arguments +min+ and <tt>-1</tt>.
  def downto(min, &block)
    return to_enum(:downto, min) unless block_given?
    if instance_of?(Date) && min.instance_of?(Date) && !@__sp_day_fraction && min.day_fraction == 0
      jd = @__sp_jd
      min_jd = min.jd
      sg = @__sp_start
      while jd >= min_jd
        obj = Date.allocate
        obj.set_jd_start(jd, sg)
        yield obj
        jd -= 1
      end
      return self
    end
    step(min, -1, &block)
  end

  # ---------------------------------------------------------------------------
  # Calendar conversion
  # ---------------------------------------------------------------------------

  # call-seq:
  #   to_date -> self
  #
  # Returns +self+.
  def to_date
    self
  end

  # call-seq:
  #    d.to_datetime  -> datetime
  #
  # Returns a DateTime whose value is the same as +self+:
  #
  #   Date.new(2001, 2, 3).to_datetime # => #<DateTime: 2001-02-03T00:00:00+00:00>
  #
  def to_datetime
    DateTime.__send__(:_new_dt_from_jd_time, @__sp_jd, 0, 0, 0, 0, 0, @__sp_start)
  end

  # call-seq:
  #   to_time -> time
  #
  # Returns a new Time object with the same value as +self+;
  # if +self+ is a Julian date, derives its Gregorian date
  # for conversion to the \Time object:
  #
  #   Date.new(2001, 2, 3).to_time               # => 2001-02-03 00:00:00 -0600
  #   Date.new(2001, 2, 3, Date::JULIAN).to_time # => 2001-02-16 00:00:00 -0600
  #
  def to_time
    year, month, day = self.class.__send__(:jd_to_gregorian, @__sp_jd)
    Time.local(year, month, day)
  end

  # ---------------------------------------------------------------------------
  # Serialization
  # ---------------------------------------------------------------------------

  # :nodoc:
  # @rbs other: Date
  def initialize_copy(other)
    # Assign every ivar in the canonical order so copies share the same shape
    # as freshly constructed instances (see #initialize). This stays an explicit
    # copy rather than delegating to #initialize: DateTime overrides #initialize
    # with an incompatible (year, month, day, ...) signature, so a shared
    # initialize_copy must not dispatch through it. The fields are read through
    # the readers below, not instance_variable_get, so the compiler knows what
    # each one holds.
    @__sp_jd            = Integer(other.copied_jd)
    @__sp_start         = Float(other.copied_start)
    @__sp_day_fraction  = other.copied_day_fraction
    @__sp_from_float    = other.__send__(:_float?)
    @__sp_year          = other.copied_year
    @__sp_month         = other.copied_month
    @__sp_day           = other.copied_day
    internal_civil
  end

  protected

  # The fields initialize_copy reads from the Date it copies.
  def copied_jd = @__sp_jd
  def copied_start = @__sp_start
  def copied_day_fraction = @__sp_day_fraction
  def copied_year = @__sp_year
  def copied_month = @__sp_month
  def copied_day = @__sp_day

  # Sets the Julian day and the cutover of a Date allocate made (and
  # nothing else), without instance_variable_set.
  # @rbs jd: Integer
  # @rbs sg: Float
  def set_jd_start(jd, sg)
    @__sp_jd = jd
    @__sp_start = sg
    self
  end

  # Sets the fraction of the day of a Date allocate made.
  def set_day_fraction(fraction)
    @__sp_day_fraction = fraction
    self
  end

  public

  # :nodoc:
  def marshal_dump
    # 6-element format: [nth, jd, df, sf, of, sg]
    # df = seconds into day (Integer), sf = sub-second fraction in nanoseconds
    nth, jd = @__sp_jd.divmod(CM_PERIOD)
    if @__sp_day_fraction
      total_sec = @__sp_day_fraction * 86400
      df_int = total_sec.floor
      sf = _dumped_nanos((total_sec - df_int) * 1_000_000_000)
      [nth, jd, df_int, sf, 0, @__sp_start]
    else
      [nth, jd, 0, 0, 0, @__sp_start]
    end
  end

  # :nodoc:
  def marshal_load(array)
    case array.length
    when 2
      # Format 1.4/1.6: [jd_like, sg_or_bool]
      jd_like, sg_or_bool = array
      sg = sg_or_bool == true ? GREGORIAN : (sg_or_bool == false ? JULIAN : sg_or_bool.to_f)
      initialize(jd_like.to_i, sg)
    when 3
      # Format 1.8: [ajd, of, sg]
      ajd, _of, sg = array
      sg = normalize_start(sg)
      raw_jd = ajd + 0.5r
      jd = raw_jd.floor
      df = raw_jd - jd
      initialize(jd, sg, nil, nil, nil, df == 0 ? nil : df)
    when 6
      # Current format: [nth, jd, df, sf, of, sg]
      nth, jd, df, sf, _of, sg = array
      jd = if nth < 0
             (nth + 1) * CM_PERIOD + (jd - CM_PERIOD)
           else
             nth * CM_PERIOD + jd
           end
      sg = normalize_start(sg)
      if df != 0 || sf != 0
        sf_r = sf.is_a?(Rational) ? (sf / 1_000_000_000) : Rational(sf.to_i, 1_000_000_000)
        initialize(jd, sg, nil, nil, nil, (Rational(df) + sf_r) / 86400)
        _loaded_nanos(sf)
      else
        initialize(jd, sg)
      end
    else
      raise TypeError, "invalid marshal data"
    end
    self
  end

  #  call-seq:
  #    deconstruct_keys(array_of_names_or_nil) -> hash
  #
  #  Returns a hash of the name/value pairs, to use in pattern matching.
  #  Possible keys are: <tt>:year</tt>, <tt>:month</tt>, <tt>:day</tt>,
  #  <tt>:wday</tt>, <tt>:yday</tt>.
  #
  #  Possible usages:
  #
  #    d = Date.new(2022, 10, 5)
  #
  #    if d in wday: 3, day: ..7  # uses deconstruct_keys underneath
  #      puts "first Wednesday of the month"
  #    end
  #    #=> prints "first Wednesday of the month"
  #
  #    case d
  #    in year: ...2022
  #      puts "too old"
  #    in month: ..9
  #      puts "quarter 1-3"
  #    in wday: 1..5, month:
  #      puts "working day in month #{month}"
  #    end
  #    #=> prints "working day in month 10"
  #
  #  Note that deconstruction by pattern can also be combined with class check:
  #
  #    if d in Date(wday: 3, day: ..7)
  #      puts "first Wednesday of the month"
  #    end
  #
  def deconstruct_keys(keys)
    unless keys.nil? || Array === keys
      raise TypeError, "wrong argument type #{keys.class} (expected Array or nil)"
    end
    if keys
      if keys.size == 1
        case keys[0]
        when :year  then { year: }
        when :month then { month: }
        when :day   then { day: }
        when :wday  then { wday: }
        when :yday  then { yday: }
        else {}
        end
      else
        h = {}
        keys.each do |k|
          case k
          when :year  then h[:year] = year
          when :month then h[:month] = month
          when :day   then h[:day] = day
          when :wday  then h[:wday] = wday
          when :yday  then h[:yday] = yday
          end
          nil  # (each drops the block's value; nil keeps the fields' values out of it)
        end
        h
      end
    else
      { year:, month:, day:, yday:, wday: }
    end
  end

  # ---------------------------------------------------------------------------
  # String formatting (delegated to strftime.rb)
  # ---------------------------------------------------------------------------

  # call-seq:
  #   asctime -> string
  #
  # Equivalent to #strftime with argument <tt>'%a %b %e %T %Y'</tt>
  # (or its {shorthand form}[rdoc-ref:language/strftime_formatting.rdoc@Shorthand+Conversion+Specifiers]
  # <tt>'%c'</tt>):
  #
  #   Date.new(2001, 2, 3).asctime # => "Sat Feb  3 00:00:00 2001"
  #
  # See {asctime}[https://linux.die.net/man/3/asctime].
  #
  def asctime
    internal_civil unless @__sp_year
    d = @__sp_day
    d_s = d < 10 ? " #{d}" : d.to_s
    y = @__sp_year
    y_s = y >= 1000 ? y.to_s : (y >= 0 ? format('%04d', y) : format('-%04d', -y))
    w = (@__sp_jd + 1) % 7
    if instance_of?(Date)
      "#{ABBR_DAYNAMES[w]} #{ABBR_MONTHNAMES[@__sp_month]} #{d_s} 00:00:00 #{y_s}"
    else
      pad2 = Date.__send__(:sp_pad2)
      "#{ABBR_DAYNAMES[w]} #{ABBR_MONTHNAMES[@__sp_month]} #{d_s} #{pad2[internal_hour]}:#{pad2[internal_min]}:#{pad2[internal_sec]} #{y_s}"
    end
  end
  alias_method :ctime, :asctime

  # call-seq:
  #   rfc3339 -> string
  #
  # Equivalent to #strftime with argument <tt>'%FT%T%:z'</tt>;
  # see {Formats for Dates and Times}[rdoc-ref:language/strftime_formatting.rdoc]:
  #
  #   Date.new(2001, 2, 3).rfc3339 # => "2001-02-03T00:00:00+00:00"
  #
  def rfc3339
    to_s << 'T00:00:00+00:00'
  end

  # call-seq:
  #   rfc2822 -> string
  #
  # Equivalent to #strftime with argument <tt>'%a, %-d %b %Y %T %z'</tt>;
  # see {Formats for Dates and Times}[rdoc-ref:language/strftime_formatting.rdoc]:
  #
  #   Date.new(2001, 2, 3).rfc2822 # => "Sat, 3 Feb 2001 00:00:00 +0000"
  #
  def rfc2822
    internal_civil unless @__sp_year
    w = (@__sp_jd + 1) % 7
    y = @__sp_year
    y_s = y >= 1000 ? y.to_s : (y >= 0 ? format('%04d', y) : format('-%04d', -y))
    if instance_of?(Date)
      "#{ABBR_DAYNAMES[w]}, #{@__sp_day} #{ABBR_MONTHNAMES[@__sp_month]} #{y_s} 00:00:00 +0000"
    else
      pad2 = Date.__send__(:sp_pad2)
      "#{ABBR_DAYNAMES[w]}, #{@__sp_day} #{ABBR_MONTHNAMES[@__sp_month]} #{y_s} #{pad2[internal_hour]}:#{pad2[internal_min]}:#{pad2[internal_sec]} #{strftime_zoff}"
    end
  end
  alias_method :rfc822, :rfc2822

  # call-seq:
  #   httpdate -> string
  #
  # Equivalent to #strftime with argument <tt>'%a, %d %b %Y %T GMT'</tt>;
  # see {Formats for Dates and Times}[rdoc-ref:language/strftime_formatting.rdoc]:
  #
  #   Date.new(2001, 2, 3).httpdate # => "Sat, 03 Feb 2001 00:00:00 GMT"
  #
  def httpdate
    return new_offset(0).__send__(:format_httpdate) if of_seconds != 0

    format_httpdate
  end

  private def format_httpdate
    internal_civil unless @__sp_year
    w = (@__sp_jd + 1) % 7
    y = @__sp_year
    y_s = y >= 1000 ? y.to_s : (y >= 0 ? format('%04d', y) : format('-%04d', -y))
    pad2 = Date.__send__(:sp_pad2)
    "#{ABBR_DAYNAMES[w]}, #{pad2[@__sp_day]} #{ABBR_MONTHNAMES[@__sp_month]} #{y_s} #{strftime_hms} GMT"
  end

  # call-seq:
  #   jisx0301 -> string
  #
  # Returns a string representation of the date in +self+
  # in JIS X 0301 format.
  #
  #   Date.new(2001, 2, 3).jisx0301 # => "H13.02.03"
  #
  def jisx0301
    internal_civil unless @__sp_year
    jd = @__sp_jd
    m = @__sp_month
    d = @__sp_day
    pad2 = Date.__send__(:sp_pad2)
    md = "#{pad2[m]}.#{pad2[d]}"
    if jd >= 2458605       # Reiwa (2019-05-01)
      "R#{format('%02d', @__sp_year - 2018)}.#{md}"
    elsif jd >= 2447535    # Heisei (1989-01-08)
      "H#{pad2[@__sp_year - 1988]}.#{md}"
    elsif jd >= 2424875    # Showa (1926-12-25)
      "S#{pad2[@__sp_year - 1925]}.#{md}"
    elsif jd >= 2419614    # Taisho (1912-07-30)
      "T#{pad2[@__sp_year - 1911]}.#{md}"
    elsif jd >= 2405160    # Meiji (1873-01-01)
      "M#{pad2[@__sp_year - 1867]}.#{md}"
    else
      to_s
    end
  end

  # call-seq:
  #   to_s -> string
  #
  # Returns a string representation of the date in +self+
  # in {ISO 8601 extended date format}[rdoc-ref:language/strftime_formatting.rdoc@ISO+8601+Format+Specifications]
  # (<tt>'%Y-%m-%d'</tt>):
  #
  #   Date.new(2001, 2, 3).to_s # => "2001-02-03"
  #
  def to_s
    internal_civil
    y = @__sp_year
    m = @__sp_month
    d = @__sp_day
    if y >= 1000
      # Fast path: 4-digit year needs no zero-padding (most common case).
      "#{y}-#{m < 10 ? '0' : ''}#{m}-#{d < 10 ? '0' : ''}#{d}"
    elsif y >= 0
      format('%04d-%02d-%02d', y, m, d)
    else
      format('-%04d-%02d-%02d', -y, m, d)
    end
  end

  # call-seq:
  #   iso8601    ->  string
  #
  # Equivalent to #strftime with argument <tt>'%Y-%m-%d'</tt>
  # (or its {shorthand form}[rdoc-ref:language/strftime_formatting.rdoc@Shorthand+Conversion+Specifiers]
  # <tt>'%F'</tt>);
  #
  #   Date.new(2001, 2, 3).iso8601 # => "2001-02-03"
  #
  alias_method :iso8601, :to_s
  alias_method :xmlschema, :iso8601

  # call-seq:
  #   inspect -> string
  #
  # Returns a string representation of +self+:
  #
  #   Date.new(2001, 2, 3).inspect
  #   # => "#<Date: 2001-02-03 ((2451944j,0s,0n),+0s,2299161j)>"
  #
  def inspect
    seconds = day_fraction * 86400
    whole = seconds.floor
    nanos = (seconds - whole) * 1_000_000_000
    nanos = nanos.numerator if nanos.denominator == 1
    nanos = "(#{nanos})" if Rational === nanos
    "#<Date: #{to_s} ((#{@__sp_jd}j,#{whole}s,#{nanos}n),+0s,#{inspect_sg}j)>"
  end

  # Format the start (cutover) for #inspect: "Inf"/"-Inf" for the infinite
  # sentinels and an integer for whole values.
  private def inspect_sg
    sg = @__sp_start
    if sg == Float::INFINITY
      'Inf'
    elsif sg == -Float::INFINITY
      '-Inf'
    elsif sg == sg.to_i
      sg.to_i.to_s
    else
      sg.to_s
    end
  end

  # override
  def freeze
    internal_civil  # compute and cache civil date before freezing
    super
  end

  # ---------------------------------------------------------------------------
  # Private helpers
  # ---------------------------------------------------------------------------

  private

  # Normalize a start value coming from old marshal formats: a Date::Infinity
  # object becomes the equivalent Float (start is stored as a Float/Integer
  # internally).
  def normalize_start(sg)
    sg.is_a?(Infinity) ? sg.to_f : sg
  end

  def _init_marshal_defaults
    @__sp_jd = 0
    @__sp_start = 2299161.0
  end

  def initialize(jd, sg, year = nil, month = nil, day = nil, df = nil)
    jd_i = Integer(jd)
    start = Float(sg.to_f)
    @__sp_jd            = jd_i
    # Store the cutover as a Float. Keeps #start, #hash and marshal output
    # consistent regardless of whether the caller passed an Integer (e.g. ITALY)
    # or a Float sentinel.
    @__sp_start         = start
    @__sp_day_fraction  = df
    # Cache the civil fields when the caller already knows them (Date.new via
    # the fast path passes them), so #year/#month/#day need not recompute them.
    # When unknown they stay nil and are computed lazily by #internal_civil.
    # Every instance assigns all three here, so the object shape is stable
    # regardless of which path constructed it. (yday/cweek/cwyear are not
    # cached; see #yday/#cweek.)
    @__sp_year          = year
    @__sp_month         = month
    @__sp_day           = day
  end

  def internal_civil
    return if @__sp_year
    jd = @__sp_jd
    if @__sp_start == Float::INFINITY       # always Julian
      b = 0
      c = jd + 32082
    elsif jd >= @__sp_start                 # Gregorian (handles -Infinity too)
      a = jd + 32044
      b = (4 * a + 3) / 146097
      c = a - (146097 * b) / 4
    else                            # Julian (before reform date)
      b = 0
      c = jd + 32082
    end
    d = (4 * c + 3) / 1461
    e = c - (1461 * d) / 4
    m = (5 * e + 2) / 153
    @__sp_day   = e - (153 * m + 2) / 5 + 1
    @__sp_month = m + 3 - 12 * (m / 10)
    @__sp_year  = 100 * b + d - 4800 + m / 10
  end

  # Compute [cwyear, cweek] from the Julian Day. Recomputed on each access
  # rather than cached, since commercial fields are rarely read repeatedly.
  def compute_commercial
    y, cw, = self.class.__send__(:jd_to_commercial, @__sp_jd, @__sp_start)
    [y, cw]
  end

end
