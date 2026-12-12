# The top level of the kernel called Fluxpinel before this script
# (test/kernel/bare.rb): the script is the main program all the same, and
# TOPLEVEL_BINDING is the binding of its top level

x = 1
p $bare_early
p TOPLEVEL_BINDING.local_variables
p TOPLEVEL_BINDING.local_variable_get(:x)
p TOPLEVEL_BINDING.receiver
