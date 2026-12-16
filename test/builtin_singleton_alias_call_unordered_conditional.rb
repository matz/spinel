# A call that may run before the alias of a builtin class method is made checks where it runs whether the alias has been made.
3.times do |i|
  class Time; class << self; alias_method :stamp, :now; end; end if i == 1
  p((Time.stamp.class rescue :nomethod))
end
