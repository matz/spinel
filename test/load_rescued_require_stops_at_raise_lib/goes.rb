class GoesA; def tag = :a; end
class GoesB; def tag = :b; end
Goes = GoesA
raise "stop" if [1].size > 5
Goes = GoesB
def goes_later = :later
