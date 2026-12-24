class S < String; end
def upcase = "toplevel"
s = S.new("hey")
p s.instance_eval { upcase }
p "hey".instance_eval { upcase }
