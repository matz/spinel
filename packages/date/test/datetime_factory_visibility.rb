require "date"

p DateTime.respond_to?(:_new_dt_from_jd_time)
p DateTime.respond_to?(:_normalize_hms)
p DateTime.respond_to?(:_check_hms_types)
p DateTime.respond_to?(:_check_time_fractions)
p DateTime.respond_to?(:_build_dt_folded)
puts DateTime.jd(2451944, 4, 5, 6)
puts DateTime.ordinal(2001, 34, 4, 5, 6)
