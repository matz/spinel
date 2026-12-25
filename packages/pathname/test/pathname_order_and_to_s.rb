# <=> puts the separator before every other character and answers nil for what
# is not a Pathname; to_s and to_path answer a copy of the path.
require "pathname"

a = Pathname.new("a/b")
p a <=> Pathname.new("a.b"), a <=> Pathname.new("a"), a <=> Pathname.new("a/b")
p a <=> "a/b", a <=> 1, a <=> nil
p %w[a.b a/b a a/b/c a-b].map { |s| Pathname.new(s) }.sort
p %w[b a/c a.c].map { |s| Pathname.new(s) }.min
p a.is_a?(Comparable)
begin
  p a < Pathname.new("b")
rescue NoMethodError => e
  puts e.message
end
p a == Pathname.new("a/b"), a == "a/b", a === Pathname.new("a/b")

s = a.to_s
s << "/changed"
t = a.to_path
t << "/changed"
p a, s, t
p a.freeze.to_s.frozen?, a.frozen?
