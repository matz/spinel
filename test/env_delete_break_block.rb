# ENV.delete's block runs for a name that is not set: a break in it ends the
# call with its value.
keys = ["SPINEL_NO_SUCH_A", "SPINEL_NO_SUCH_B"]
keys.each { |e| ENV.delete(e) { |*| break 9 } }
p ENV.delete(keys[0]) { |k| break k.size }
p ENV.delete(keys[1]) { |k| k + "?" }
ENV["SPINEL_SET_C"] = "c"
p ENV.delete("SPINEL_SET_C") { |*| break 9 }, ENV["SPINEL_SET_C"]
