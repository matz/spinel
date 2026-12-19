def t2 = (return 1, 2)
p t2
def t3 = (return "a", :b, nil)
p t3
def t5 = (puts "x"; return 1, 2.5)
p t5
def t6(x) = (return x, x * 2)
p t6(3)
def t7 = (return *[1, 2], 3)
p t7
def t8 = ((return 4, 5))
p t8
class K
  def m = (return self.class, 1)
end
p K.new.m
def t9 = (return)
p t9
def t10 = (raise "boom")
begin; t10; rescue => e; p e.message; end
