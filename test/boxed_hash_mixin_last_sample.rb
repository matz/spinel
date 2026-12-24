module Em; def last = :em; def mid = :mid; end
class Hash; include Em; end
p [{a: 1}, [1]].map { |v| [v.last, (v.mid rescue :nomid)] rescue $!.class }
