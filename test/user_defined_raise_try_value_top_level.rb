# A top-level raise the program defines returns: the begin/rescue and the
# rescue modifier around a bare raise answer its value.
def raise(*a) = "top"

def try_begin
  x = begin; raise "x"; rescue; 5; end
  x
end

def try_mod
  x = (raise "x" rescue 5)
  x
end

p try_begin
p try_mod
