class Q; end
class R; end
begin; p Q.new.send(:y); rescue NoMethodError; puts "NME-send"; end
begin; p R.new.y; rescue NoMethodError; puts "NME-call"; end
class Q; def y = 1; end
class R; def y = 2; end
p Q.new.y, R.new.y
