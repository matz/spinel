# A call that may run before the alias of a builtin class method is made checks where it runs whether the alias has been made.
blk = proc { Time.stamp.class }
class Time; class << self; alias_method :stamp, :now; end; end
p blk.call
p [1].map { Time.stamp.class }
