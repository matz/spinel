# A call of an undefined builtin method runs its arguments and its block
# argument before it raises NoMethodError, as CRuby does.
class Array; undef_method :each; undef_method :each_slice; end
class Hash; undef_method :each; end
class String; undef_method :each_char; end
def mb(t = "mb"); puts t; proc {}; end
def arg(t); puts t; 2; end
begin; [1].each(&mb); rescue NoMethodError => e; p e.message, e.args, e.name; end
begin; [1].each_slice(arg("a1"), &mb("b1")); rescue NoMethodError => e; p e.args; end
begin; [1].each(&nil); rescue NoMethodError => e; p e.args; end
begin; [1].each(&:to_s); rescue NoMethodError => e; p e.args; end
begin; {a: 1}.each(&mb("h")); rescue NoMethodError => e; p e.message; end
begin; "ab".each_char(&mb("s")); rescue NoMethodError => e; p e.message; end
x = [3]
r = begin; x.each(&mb("in var")); rescue NoMethodError => e; e.receiver; end
p r
def m(a) = a.each(&mb("in def"))
begin; m([4]); rescue NoMethodError => e; p e.receiver; end
[1, 2].map { |v| begin; [v].each(&mb("loop #{v}")); rescue NoMethodError; :caught; end }.then { p _1 }
