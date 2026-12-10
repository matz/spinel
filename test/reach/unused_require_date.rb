# A required library whose classes the program never names compiles none of
# their methods: date's Date#<=> and Date.civil were kept because `<=>` and
# `new` are called somewhere, and every initialize was reached (#10592).
# Internal lookup tables in Date are initialized lazily, so Date's singleton
# helpers are pruned as well when Date is unused.
# absent: sp_Date_s_civil sp_Date__lt_set_gt sp_Date_jd sp_Date_s_compute_3key sp_marshal_v sp_marshal_mark_active sp_marshal_obj_dump
require "date"
puts "x"
