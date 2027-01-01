# frozen_string_literal: true

# Constants
class Date
  # An array of strings of full month names in English.  The first
  # element is nil.
  MONTHNAMES = [nil, 'January', 'February', 'March', 'April', 'May', 'June',
                'July', 'August', 'September', 'October', 'November', 'December'].freeze
  # An array of strings of abbreviated month names in English.  The
  # first element is nil.
  ABBR_MONTHNAMES = [nil, 'Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun',
                     'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'].freeze
  # An array of strings of the full names of days of the week in English.
  # The first is "Sunday".
  DAYNAMES = %w[Sunday Monday Tuesday Wednesday Thursday Friday Saturday].freeze
  # An array of strings of abbreviated day names in English.  The
  # first is "Sun".
  ABBR_DAYNAMES = %w[Sun Mon Tue Wed Thu Fri Sat].freeze

  # The Julian day number of the day of calendar reform for Italy
  # and some catholic countries.
  ITALY     = 2299161 # 1582-10-15
  # The Julian day number of the day of calendar reform for England
  # and her colonies.
  ENGLAND   = 2361222 # 1752-09-14
  # The Julian day number of the day of calendar reform for the
  # proleptic Julian calendar.
  JULIAN    = Float::INFINITY
  # The Julian day number of the day of calendar reform for the
  # proleptic Gregorian calendar.
  GREGORIAN = -Float::INFINITY

  # Julian day cycle used by the six-field Marshal format.
  CM_PERIOD = 213447717
  private_constant :CM_PERIOD

  # === Calendar computation (from core.rb) ===

  # Days in month for Gregorian calendar.
  DAYS_IN_MONTH_GREGORIAN = [0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31].freeze
  private_constant :DAYS_IN_MONTH_GREGORIAN

  # Precomputed month offset for Julian Day computation:
  #   GJD_MONTH_OFFSET[m] == (306001 * (gm + 1)) / 10000
  # where gm = m + 12 for m <= 2, else gm = m.
  # Used to avoid an integer multiply in the hot path of civil_to_jd.
  GJD_MONTH_OFFSET = [nil, 428, 459, 122, 153, 183, 214, 244, 275, 306, 336, 367, 397].freeze
  private_constant :GJD_MONTH_OFFSET

  # === String formatting (from strftime.rb) ===

  DEFAULT_STRFTIME_FMT = '%F'
  private_constant :DEFAULT_STRFTIME_FMT

  YMD_FMT = '%Y-%m-%d'
  private_constant :YMD_FMT

  # Maximum allowed format width to prevent unreasonable memory allocation
  STRFTIME_MAX_WIDTH = 65535
  private_constant :STRFTIME_MAX_WIDTH

  class << self
    private

    def sp_cache_tables?
      return false if frozen?
      return true unless defined?(Ractor)

      ractor = Object.const_get(:Ractor)
      ractor.current == ractor.main
    end

    # 3-byte integer key lookup tables for O(1) abbreviated name matching,
    # lazily initialized on first lookup.
    # Key = (byte0_lower << 16) | (byte1_lower << 8) | byte2_lower
    # Value = [index, full_name_length]
    def sp_abbr_day_3key
      return @__sp_abbr_day_3key if @__sp_abbr_day_3key
      tbl = ABBR_DAYNAMES.each_with_index.to_h { |n, i|
        [compute_3key(n), [i, DAYNAMES[i].length].freeze]
      }.freeze
      @__sp_abbr_day_3key = tbl if sp_cache_tables?
      tbl
    end

    def sp_abbr_month_3key
      return @__sp_abbr_month_3key if @__sp_abbr_month_3key
      tbl = ABBR_MONTHNAMES.each_with_index.each_with_object({}) { |(n, i), h|
        next if n.nil?
        h[compute_3key(n)] = [i, MONTHNAMES[i].length].freeze
      }.freeze
      @__sp_abbr_month_3key = tbl if sp_cache_tables?
      tbl
    end

    # Case-insensitive abbreviated month name -> month number (1-12)
    def sp_abbr_month_num
      return @__sp_abbr_month_num if @__sp_abbr_month_num
      tbl = ABBR_MONTHNAMES.each_with_index.each_with_object({}) { |(n, i), h|
        next if n.nil?
        h[n.downcase] = i
      }.freeze
      @__sp_abbr_month_num = tbl if sp_cache_tables?
      tbl
    end

    # Case-insensitive abbreviated day name -> wday number (0-6)
    def sp_abbr_day_num
      return @__sp_abbr_day_num if @__sp_abbr_day_num
      tbl = ABBR_DAYNAMES.each_with_index.to_h { |n, i| [n.downcase, i] }.freeze
      @__sp_abbr_day_num = tbl if sp_cache_tables?
      tbl
    end

    # Lowercase full name strings for StringScanner-based head matching
    def sp_day_lower_strs
      return @__sp_day_lower_strs if @__sp_day_lower_strs
      tbl = DAYNAMES.map { |n| n.downcase.freeze }.freeze
      @__sp_day_lower_strs = tbl if sp_cache_tables?
      tbl
    end

    def sp_month_lower_strs
      return @__sp_month_lower_strs if @__sp_month_lower_strs
      tbl = MONTHNAMES.map { |n| n&.downcase&.freeze }.freeze
      @__sp_month_lower_strs = tbl if sp_cache_tables?
      tbl
    end

    # Wday lookup from full day name (lowercase key).
    def sp_httpdate_full_wday
      return @__sp_httpdate_full_wday if @__sp_httpdate_full_wday
      tbl = DAYNAMES.each_with_index.to_h { |n, i| [n.downcase, i] }.freeze
      @__sp_httpdate_full_wday = tbl if sp_cache_tables?
      tbl
    end

    # Pre-computed 2-digit zero-padded strings for 0..99, lazily initialized.
    def sp_pad2
      return @__sp_pad2 if @__sp_pad2
      tbl = (0..99).map { |n| format('%02d', n).freeze }.freeze
      @__sp_pad2 = tbl if sp_cache_tables?
      tbl
    end

    # Era base year for JIS X 0301 era letters.
    def sp_jisx0301_era(ch)
      case ch
      when 'm' then 1867
      when 't' then 1911
      when 's' then 1925
      when 'h' then 1988
      when 'r' then 2018
      else nil
      end
    end

    # Priority table for completing partial date fragments (same order as C)
    def sp_complete_frags_tab
      return @__sp_complete_frags_tab if @__sp_complete_frags_tab
      tbl = [
        [:time,       [:hour, :min, :sec]],
        [nil,         [:jd]],
        [:ordinal,    [:year, :yday, :hour, :min, :sec]],
        [:civil,      [:year, :mon, :mday, :hour, :min, :sec]],
        [:commercial, [:cwyear, :cweek, :cwday, :hour, :min, :sec]],
        [:wday,       [:wday, :hour, :min, :sec]],
        [:wnum0,      [:year, :wnum0, :wday, :hour, :min, :sec]],
        [:wnum1,      [:year, :wnum1, :wday, :hour, :min, :sec]],
        [nil,         [:cwyear, :cweek, :wday, :hour, :min, :sec]],
        [nil,         [:year, :wnum0, :cwday, :hour, :min, :sec]],
        [nil,         [:year, :wnum1, :cwday, :hour, :min, :sec]],
      ]
      tbl.each do |entry|
        entry[1].freeze
        entry.freeze
        nil
      end
      tbl.freeze
      @__sp_complete_frags_tab = tbl if sp_cache_tables?
      tbl
    end
  end
end
