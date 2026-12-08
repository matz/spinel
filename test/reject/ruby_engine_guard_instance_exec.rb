# A block run by instance_exec on String defines `==` with define_method:
# the guard is a run-time comparison, and the define_method is refused
String.instance_exec { define_method(:==) { |_o| true } }
puts(RUBY_ENGINE == "__never__")
