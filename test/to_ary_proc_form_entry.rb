# A to_ary that forwards its block, in a class of a program whose files load
# one another, compiles beside the blocks that take their arguments apart
require_relative "to_ary_proc_form_entry/conv"
require_relative "to_ary_proc_form_entry/enum"
require_relative "to_ary_proc_form_entry/infl"

u = ActiveSupport::Inflector::Inflections::Uncountables.new
u.instance_variable_set(:@members, [1, 2])
p u.to_ary, u.respond_to?(:to_ary)
p [[3, 4]].map { |a, b| b }
