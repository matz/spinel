# frozen_string_literal: true
# Thread::Backtrace::Location#absolute_path returns nil for eval, class_eval,
# module_eval, instance_eval, and Binding#eval (even when given a filename
# argument), while returning the real path for a file on disk.

main_loc = caller_locations(0, 1).first
p [:main_abs, main_loc.absolute_path == File.realpath(__FILE__)]

l1 = eval("caller_locations(0, 1).first")
p [:eval_default, l1.path.start_with?("(eval at "), l1.absolute_path]

l2 = eval("caller_locations(0, 1).first", nil, "virtual/foo.rb", 10)
p [:eval_rel, l2.path, l2.lineno, l2.absolute_path]

l3 = eval("caller_locations(0, 1).first", nil, __FILE__, 1)
p [:eval_real_name, l3.path == __FILE__, l3.absolute_path]

l4 = binding.eval("caller_locations(0, 1).first", "bind.rb", 5)
p [:binding_eval, l4.path, l4.lineno, l4.absolute_path]

class EvalLocHost
  class_eval("def ce; caller_locations(0, 1).first; end", "app/views/a.erb", 2)
  module_eval("def me; raise 'boom'; end", "/abs/fake.rb", 7)
end
h = EvalLocHost.new
l5 = h.ce
p [:class_eval, l5.path, l5.lineno, l5.absolute_path]

l6 = h.instance_eval("caller_locations(0, 1).first", "inst.rb", 3)
p [:instance_eval, l6.path, l6.lineno, l6.absolute_path]

begin
  h.me
rescue => e
  loc = e.backtrace_locations.first
  p [:rescue_eval, loc.path, loc.lineno, loc.absolute_path]
end
