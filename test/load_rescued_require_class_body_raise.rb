# A raise in a class body of a file a rescued require loads ends the load
# there: a def after it in the body never ran. So does a raise in a file
# that file requires, which skips the rest of both.

require_relative "load_rescued_require_class_body_raise_lib/first" rescue p $!.message
p First.new.before
p((First.new.first_after rescue $!.class))
p First.method_defined?(:first_after)

begin
  require_relative "load_rescued_require_class_body_raise_lib/second"
rescue
  p $!.message
end
p SECOND
p((Second.new.second_after rescue $!.class))

require_relative "load_rescued_require_class_body_raise_lib/outer" rescue p $!.message
p Inner.new.inner_m
p((Inner.new.inner_after rescue $!.class))
p defined?(Outer)

require_relative "load_rescued_require_class_body_raise_lib/late" rescue p $!.message
p(("".never_m rescue $!.class))

begin
  require_relative "load_rescued_require_class_body_raise_lib/through"
rescue
  p $!.message
end
p((Body.new.body_after rescue $!.class))

# a load that raises nothing runs both files whole
begin
  require_relative "load_rescued_require_class_body_raise_lib/optional"
rescue LoadError
  p :missing
end
p OPT, Optional.new.opt, Part.new.part
p Part.method_defined?(:part)
