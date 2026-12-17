# A block parameter holding a Regexp or a class with class methods of
# the builtin names, captured by a lambda: each arm answers its own.
class W
  def self.source = :sym
  def self.inspect = 42
  def self.options = "opts"
end
[/a/, W].each do |v|
  p v.source
  p v.inspect
  p v.options
  -> { v }.call
end
class X
  def self.name = 7
end
["str", X].each do |v|
  p v.size rescue p :no
  -> { v }.call
end
[/b/i, W].each { |v| s = v.source; -> { v }.call; p s }
