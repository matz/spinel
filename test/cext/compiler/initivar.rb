require_relative "initivar"
GC.start
p InitIvar::COUNT
p InitIvar::Thing.instance_variable_get(:@count)
p InitIvar.instance_variable_get(:@label)
