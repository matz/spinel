# ENV's filters in place hand their block a String key and value, whatever
# a line of the block that never runs would make of them.
ENV["ZZ_C"] = "1"
ENV["ZZ_D"] = "2"
ENV.delete_if { |k, v| k << :sym if ARGV.size > 99; k.start_with?("ZZ_C") }
p ENV.key?("ZZ_C"), ENV.key?("ZZ_D")
p ENV.reject! { |k, v| v << 1 if ARGV.size > 99; v == "2" && k.end_with?("D") }.nil?
p ENV.key?("ZZ_D")
ENV["ZZ_E"] = "3"
ENV.keep_if { |k, v| k << :sym if ARGV.size > 99; !k.start_with?("ZZ_E") }
p ENV.key?("ZZ_E")
