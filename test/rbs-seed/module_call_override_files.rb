# A bare call in a module's method, in files a program requires: the call
# reaches the override a module in front of the signed one makes, from the
# one class whose ancestors hold the caller, and a module included later
# that includes the signed module again adds it nowhere.
require "json"
require_relative "module_call_override_files/plain_host"
require_relative "module_call_override_files/tagged_host"
puts McfHost.new.mcf_text
puts McfPlain.new.mcf_one
p McfHost.ancestors.take(5)
