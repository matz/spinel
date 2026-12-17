# A loop block that holds a break (its own, or an inner while's, which
# leaves the while only) answers the StopIteration's result when an
# external Enumerator ends it, and the break's value when the break does.
e = [1, 2].each
r = loop { break 7 if ARGV.size > 99; e.next }
p r
e = [1, 2].each
r = loop { while ARGV.size > 99 do break end; e.next }
p r
e = (1..3).each
r = loop { while ARGV.size > 99 do break end; e.next }
p r
e = [1, 2].each
r = loop { i = 0; while i < 2 do i += 1; break if i > 5 end; e.next }
p r
e = [1, 2].each
r = loop { x = e.next; break x * 10 if x == 2 }
p r
e = [1, 2].each
r = loop { until ARGV.size < 99 do break 3 end; break "s" if ARGV.size > 50; e.next }
p r
r = loop { break }
p r
r = loop { while true do break end; break 5 }
p r
