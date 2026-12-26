# A class's own method_missing answers a call on a value a yield hands on,
# which may be the class, a builtin's Class object or a builtin's value,
# where a reopened builtin has its own hook.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
class Hooked
  def self.method_missing(name, *args) = [:hooked, name, args]
end
class Range
  def method_missing(name, *args) = [:range_hook, name]
end
y([Hooked, "s", 1..2, 5, String, Integer]) { |v| v }.each do |k|
  begin
    p k.zork(1, "two")
  rescue NoMethodError => e
    p [e.name, e.args, e.receiver.inspect]
  end
end
y([Hooked, Array, 3..4]) { |v| v }.each do |k|
  p((k.glow rescue $!.name))
end
# a name a builtin's value may answer (Enumerator#peek): the class values
# take their hooks, the builtin values their own methods
module Hm
  def self.method_missing(name, *args) = [:hm, name]
end
y([Hooked, Array, Hm, Comparable, 3..4, "s", [1].each, 5]) { |v| v }.each do |k|
  p((k.peek(1) rescue $!.class == NoMethodError ? [$!.name, $!.args] : $!.class))
end
y([Hooked, 3..4, 7]) { |v| v }.each do |k|
  p((k.peek rescue [$!.class, $!.name]))
end
