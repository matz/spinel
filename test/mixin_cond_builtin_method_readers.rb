# A Method of a builtin's name that `include M if cond` or `prepend M if cond`
# brings, where the mixin may not have run: until it runs the Method is the
# builtin's, whose owner is the builtin's, and in a reopening whose
# source_location is nil where CRuby writes it in C; after, the module's.
# Each shape with the condition false (F) and true (T).
module MS; def to_s = "ms"; def inspect = "mi"; def tap = :mt; end
class SF; include MS if ARGV.size > 3; end
class ST; include MS if ARGV.empty?; end
m = SF.new.method(:tap)
p m.owner, m.call { }.class, ST.new.method(:tap).owner, ST.new.method(:inspect).owner
# in a reopening that may not run
class RF; end
class RF; include MS; end if ARGV.size > 3
class RT; end
class RT; include MS; end if ARGV.empty?
p RF.new.method(:to_s).source_location, RT.new.method(:to_s).source_location.last
q = RF.new.method(:inspect)
p q.source_location, q.owner
# a prepend in front of the class's own def, its Method asked only its position
module MP; def m = :mp; end
class PF; def m = :pf; end
class PF; prepend MP; end if ARGV.size > 3
class PT; def m = :pt; prepend MP if ARGV.empty?; end
p PF.new.method(:m).source_location.last, PT.new.method(:m).source_location.last
