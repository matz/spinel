# a method of the program's named instance_eval or class_exec, handed a block that
# returns, at a method's end: its own answer stands where it does not run the block
class K
  def instance_eval(go = false)
    yield if go
    7
  end
  def class_exec(n) = n
end
def tail(o)
  o.instance_eval { return 1 }
end
p tail(K.new)
def tail2(o)
  o.instance_eval(true) { return 1 }
end
p tail2(K.new)
def t3(o) = o.class_exec(9) { return 1 }
p t3(K.new)
module M
  def instance_eval = 8
end
class Q; include M; end
def u(o)
  o.instance_eval { return 1 }
end
p u(Q.new)
