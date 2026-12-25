module A; def who; :a; end; end
module B; def who; :b; end; end
include A
include B
class K; include A; end
p K.new.who
p K.ancestors.first(3)
