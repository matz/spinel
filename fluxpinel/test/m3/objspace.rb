# require "objspace": ObjectSpace.memsize_of. The sizes are those of the
# implementation, so the test reads their order only.
p ObjectSpace.respond_to?(:memsize_of)
p require("objspace"), require("objspace")
p [nil, true, false, 1, :a, 1.5].map { |v| ObjectSpace.memsize_of(v) }
small = ObjectSpace.memsize_of("x")
p small.class, small > 0
p ObjectSpace.memsize_of("x" * 5000) >= 5000
p ObjectSpace.memsize_of([1] * 5000) > ObjectSpace.memsize_of([1])
p ObjectSpace.memsize_of((1..500).to_h { |i| [i, i] }) > ObjectSpace.memsize_of({})
p ObjectSpace.memsize_of(Object.new) > 0, ObjectSpace.memsize_of(String) > 0, ObjectSpace.memsize_of(/a/) > 0
