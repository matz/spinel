# The clocks and limits a platform may lack are asked at run time of a class
# value that is not written as Process: CLOCK_UPTIME_RAW is not Linux's,
# and RLIM_SAVED_CUR is asked as the second constant, not RLIM_INFINITY.
# present: sp_process_clock_defined("UPTIME_RAW")
# present: sp_process_clock_defined("UPTIME_RAW_APPROX")
# present: sp_process_rlim_defined(1)
# present: sp_process_rlim_defined(2)
k = ARGV.empty? ? Process : Math
[k.const_defined?(:CLOCK_UPTIME_RAW), k.const_defined?(:RLIM_SAVED_CUR), k.const_defined?(:RLIM_SAVED_MAX),
 Process.const_defined?(:CLOCK_UPTIME_RAW_APPROX)].each { |x| p x == true || x == false }
p k.const_defined?(:RLIM_INFINITY)
