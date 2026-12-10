# The program tools/mcu_defines_check.sh links against the runtime built under
# the bare-metal defines (SP_NO_SLAB, SP_NO_GC_PHASES): strings, arrays and
# hashes that die young and old, so minor and full collections both run.
a = []
200000.times { |i| a << "s#{i}"; a.shift if a.size > 100 }
h = {}
50000.times { |i| h[i % 977] = [i, i.to_s] }
puts a.size, h.size, a.last, h[5].inspect
