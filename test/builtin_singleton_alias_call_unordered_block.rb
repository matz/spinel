# A call that may run before the alias of a builtin class method is made checks where it runs whether the alias has been made.
at_exit { p Time.stamp.class }
f = -> { Time.stamp.class }
class Time; class << self; alias_method :stamp, :now; end; end
p f.call
