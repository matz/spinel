# A receiver which runs statements runs once, where its value may be nil.
def int(f) = f ? nil : 1
def flt(f) = f ? nil : 1.5
$log = []
p((begin; $log << :a; int(true); end).eql?(int(true)))
p((begin; $log << :b; int(false); end).equal?(int(false)))
p((if $log.size > 1 then $log << :c; flt(false); end).eql?(1.5))
p((begin; $log << :d; int(false); end) == 1, (begin; $log << :e; int(false); end) + 1)
p((case 1 when 1 then $log << :f; flt(false); end).floor)
p $log
