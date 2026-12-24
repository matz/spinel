module M; def v = 50; end
class P5; attr_reader :v; def initialize; @v = 1; end; end
class D5 < P5; end
class P5; prepend M; end
p P5.new.v
p D5.new.v
