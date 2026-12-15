# A call that may run before the alias of a builtin class method is made checks where it runs whether the alias has been made.
p((Time.stamp.class rescue :nomethod)); class Time; class << self; alias_method :stamp, :now; end; end; p Time.stamp.class
