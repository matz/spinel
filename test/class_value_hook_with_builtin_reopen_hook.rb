# A class's own method_missing answers a call on a value that may be the
# class or a builtin's value, where a reopened builtin has its own hook:
# a value of a builtin without one misses the call as written, its name
# and its arguments on the exception.
class Hooked
  def self.method_missing(name, *args) = [:hooked, name, args]
end
class Range
  def method_missing(name, *args) = [:range_hook, name]
end
[Hooked, "s", 1..2, 5].each do |k|
  begin
    p k.zork(1, "two")
  rescue NoMethodError => e
    p [e.message, e.name, e.args]
  end
end
[Hooked, "s"].each do |k|
  begin
    p k.zork
  rescue NoMethodError => e
    p [e.message, e.name, e.args]
  end
end
