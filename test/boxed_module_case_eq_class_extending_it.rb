# A module held boxed (a local that may be nil) === a class that extends
# it is true, as with the constant.
module E; end
class K; extend E; end
class N; end
m = E
m = nil if ARGV.size > 99
p m === K
p m === N
p [K, N, 3].select { |k| [E, nil][0] === k }
p [K, N, 3].grep(m)
p [K, N, 3].count { |k| case k when m then true end }
p [K, N, 3].any?(m)
