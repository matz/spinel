# spinel: gc-stress
# Method#parameters on a Method nothing else holds (`1.5.method(:round)`
# written straight into the call): the list is built from the Method after
# the first allocation, so the Method is rooted for the call, or a
# collection there frees it under the reads.

p 1.5.method(:round).parameters
p "s".method(:length).parameters
p({a: 1}.method(:fetch).parameters)
p 3.method(:clamp).parameters
3.times { |i| p [i, 2.5.method(:floor).parameters] }
