# A class body in a `begin` used as a value is placed at its statement as a conditional value: a lambda that
# reopened the class before it does not win over it.
class K; def m = 1; end
l = -> { class K; def m = 6; end }
l.call
z = (begin (class K; def m = 10; end; 0) rescue 1 end)
p K.new.m
z = begin; (class K; def m = 11; end; 0); end
p K.new.m
z = (begin (class K; def m = 12; end; 0) ensure 1 end)
p K.new.m
z = (begin 1 rescue (class K; def m = 13; end; 0) end)
p K.new.m
z = (begin raise "x" rescue (class K; def m = 14; end; 0) end)
p K.new.m
def boom = raise("boom")
z = (begin [boom, (class K; def m = 15; end; 0)] rescue 1 end)
p K.new.m
p z
