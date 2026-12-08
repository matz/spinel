class PickA; def tag = :a; end
class PickB; def tag = :b; end
Pick = PickA
raise "stop" if [1].size > 0
Pick = PickB
