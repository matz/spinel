# the status of a command with nothing in it, with no child before it
def splat(*a) = system(*a)
p $?
p splat("  ")
p $?.class, $?.exitstatus
