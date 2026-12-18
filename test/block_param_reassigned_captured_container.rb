# A block parameter the body reassigns with a container under a run-time
# condition, read in a nested block (which keeps the parameter's slot): the
# slot holds the yielded element and the container both.
c = ARGV.size > 99
[5].each { |n| n = nil.to_a if c; [1].each { p n } }
[6].each { |n| n = nil.to_a unless c; [1].each { p n } }
[7].each { |n| n = {} if c; [1].each { p n } }
[8].each { |n| n = {} unless c; [1].each { p n } }
[9].each { |n| n = [1].map { 2 } unless c; [1].each { p n } }
%w[a b].each { |s| s = [s] unless c; [1].each { p s } }
p (2..9).lazy.select { |n| n = nil.to_a if c; [1].each { n }; true }.first(2)
p (2..9).lazy.select { |n| n = nil.to_a unless c; [1].each { n }; true }.first(2)
