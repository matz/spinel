# A send of a Kernel function that leaves a block unused, given a literal
# block, runs the function, as the call without the block does.
class K; end; o = K.new
r = []
r << o.send(:format, "%d", 1) { raise "ran" }
r << o.send(:sprintf, "%x", 255) { raise "ran" }
r << o.send(:Integer, "7") { raise "ran" }
r << o.send(:Float, "1.5") { raise "ran" }
r << o.send(:String, 3) { raise "ran" }
r << o.send(:Array, 3) { raise "ran" }
r << o.send(:rand, 1) { raise "ran" }
o.send(:puts, "pu") { raise "ran" }
o.send(:print, "pr\n") { raise "ran" }
o.send(:p, 9) { raise "ran" }
o.send(:printf, "%d\n", 5) { raise "ran" }
o.send(:putc, 65) { raise "ran" }
p 5.send(:format, "%d", 1) { }
p 5.__send__(:format, "%03d", 2) { raise "ran" }
p r
