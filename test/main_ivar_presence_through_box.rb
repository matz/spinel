# instance_variable_defined? and instance_variables on a boxed receiver that
# is main see the ivars main holds in its own slots: those main assigns, and
# those a store through the box put there, but not one only declared.
o = [self, Object.new].first
p o.instance_variable_defined?(:@x), o.instance_variables
@a = 1
p o.instance_variable_defined?(:@a), o.instance_variables
@late = 2 if ARGV.size > 5
p o.instance_variable_defined?(:@late)
o.instance_variable_set(:@late, 3)
p o.instance_variable_defined?(:@late), o.instance_variables
# nil is a value: an ivar assigned nil is defined
@n = nil
p o.instance_variable_defined?(:@n)
# a name main never writes itself lives in its table
o.instance_variable_set(:@other, 4)
p o.instance_variable_defined?(:@other), o.instance_variables
# a computed name
[:@a, :@zz, :@other].each { |nm| p o.instance_variable_defined?(nm) }
# defined? agrees
p defined?(@late), defined?(@never)
# through a top-level method whose receiver is main
def ivs(r) = [r.instance_variable_defined?(:@a), r.instance_variables.size]
p ivs([self, 1].first)
p ivs([Object.new, self].first)
