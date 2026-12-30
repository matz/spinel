# A file that a method may require and the program requires as it starts: from
# the program's own require on, the method it gives Kernel answers a call on an
# object whose class has a method_missing, as on a plain object.
require_relative "method_missing_beside_file_required_in_method_lib/user"
p User::Hook.new.send(:conv, 1)
p User::Hook.new.instance_eval { conv(1) }
require_relative "method_missing_beside_file_required_in_method_lib/conv"
p User::Plain.new.run
p User::Hook.new.run
p User::Plain.new.instance_eval { conv(1) }
p User::Hook.new.instance_eval { conv(1) }
p User::Hook.new.send(:conv, 1)
p User::Hook.new.other(1)
%w[conv other].each { |name| p User::Hook.new.send(name, 2) }
p User.later
p User::Plain.new.run
p User::Hook.new.run
