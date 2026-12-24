class Foo; end
def t1 = 1
public :t1
p((Foo.new.t1 rescue :private))
p((3.t1 rescue :private))
public
def t4 = 4
p((Foo.new.t4 rescue :private))
public def t13 = 3
p((Foo.new.t13 rescue :private))
