class NilClass; def to_s_x = "nil!"; end
def mk(f) = f ? 7 : nil
x = mk(false)
y = mk(true)
begin; p x.to_s_x; rescue NoMethodError => e; puts "NME x"; end
begin; p y.to_s_x; rescue NoMethodError => e; puts "NME y"; end
