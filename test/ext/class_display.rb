# Only the host calls ExtShow.show. A class's own to_s, inspect and to_str, and
# a reopened builtin's inspect and to_s, reach the runtime through hooks that
# an extension must define as a program does.
class ExtShown
  def self.to_s = "shown"
  def self.inspect = "<shown>"
  def self.to_str = "str"
end
class Array
  def inspect = "ary"
end
class Integer
  def to_s = "int"
end
module ExtShow
  def self.show = "#{ExtShown} #{[ExtShown, 1].first.inspect} #{"a" + [ExtShown, 1].first} #{[[1], :a].first.inspect} #{[1, :a].first}"
end
