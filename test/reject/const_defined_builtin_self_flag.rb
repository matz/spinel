# const_defined? with an inherit flag on a reopened builtin's own self, by a name known only at run time: its
# constants are not in the program's classes, so the call is refused, not answered false
class Float
  def self.has(name) = const_defined?(name, false)
end
p Float.has(:INFINITY)
