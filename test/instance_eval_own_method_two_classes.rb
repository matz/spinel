# an instance_eval block that returns, on a value of one of two classes, one with
# an instance_eval of its own that does not run it
class K
  def instance_eval
    7
  end
end
class L; end
def tail(o)
  o.instance_eval { return 1 }
end
p tail(K.new), tail(L.new)
