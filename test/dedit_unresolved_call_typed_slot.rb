# A call no class answers, in a program that edits visibility at run time,
# into a typed slot: the slot takes the raise of the call behind the check.
class J
end
class K
  def self.hide_by(name) = private(name)
end
def chk(tag, j, k) = p(tag)
unless ARGV.size > 99 then j = J.new end
k = K.new
k = (k.is_a?(Integer) ? k + 0 : k)
chk(:before, j, k)
k2 = K.new
begin
  k2 = (k2.is_a?(K) ? k2 - 1 : k2)
rescue NoMethodError => e
  p e.name
end
p k2.class
