class StopsA; def tag = :a; end
class StopsB; def tag = :b; end
Stops = StopsA
raise "stop" if [1].size > 0
Stops = StopsB
def stops_later = :later
class StopsA; def more = :more; end
