# Method#owner of a private builtin method (initialize) captured on a
# boxed block parameter that the block also writes is the class that
# defines it for the value the parameter holds.
[/a/, "s", [1], 3, Object.new].each do |v|
  m = v.method(:initialize)
  p m.owner
  v = nil if ARGV.size > 99
end
x = [:a, "b"][ARGV.size]
x = nil if ARGV.size > 99
p x.method(:initialize).owner
