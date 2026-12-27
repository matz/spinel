module R
  def respond_to_missing?(n, p = false) = n == :hi || super
end
class T; end
o = T.new
o.extend(R) if ARGV.size > 3
p o.respond_to?(:hi), o.respond_to?(:other)

u = T.new
u.extend(R)
p u.respond_to?(:hi), u.respond_to?(:other)

class K; include R if ARGV.size > 3; end
p K.new.respond_to?(:hi)
v = T.new
v.extend(R) if ARGV.size > 3
p v.respond_to?(:hi)
