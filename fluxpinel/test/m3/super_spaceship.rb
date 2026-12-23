# super in a <=> that the class defines reaches the one of Object
class T; def <=>(o) = super; end
t = T.new
p t.<=>(t), t.<=>(1), (t.<=>(1, 2) rescue $!.message)
class E1 < T; def ==(o) = true; end
p E1.new <=> 3
module CM; def <=>(o) = [:cm, super]; end
class V; include CM; end
p V.new <=> 1
class St < Struct.new(:a); def <=>(o) = super; end
p St.new(1) <=> St.new(1), St.new(1) <=> St.new(2)
class S2 < String; def <=>(o) = super; end
p S2.new("a") <=> "b"
p Object.new.<=>(1)
class K; def self.<=>(o) = super; end
p K <=> Object, K <=> 3
b = BasicObject.new
class BB < BasicObject; def <=>(o) = super; end
begin; BB.new <=> 1; rescue NoMethodError => e; puts e.message; end
