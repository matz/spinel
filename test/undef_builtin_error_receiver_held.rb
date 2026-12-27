class Array; undef_method :first; end
class String; undef_method :center; end
a = [1, 2]
begin; a.first((a = [9]; 1)); rescue NoMethodError => e; p e.receiver; end
class Foo; def initialize; @a = [3]; end
  def go; @a.first((@a = [8]; 1)); rescue NoMethodError => e; p e.receiver; end; end
Foo.new.go
s = "ab"
begin; s.center((s = "zz"; 5)); rescue NoMethodError => e; p e.receiver; end
