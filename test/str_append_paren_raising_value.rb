# `out << (nil; stub.join("."))` where stub only raises builds and raises
# where it runs; `out << (nil; nil)` raises TypeError.
def stub
  raise NotImplementedError, "stubbed"
end

def build(flag)
  out = +""
  if flag
    out << (nil; stub.join("."))
  else
    out << "x"
  end
  out
end

p build(false)
begin
  build(true)
rescue NotImplementedError => e
  p e.message
end

def nothing(flag)
  out = +"a"
  out << (flag; nil) if flag
  out << ("b"; "c")
  out
end
p nothing(false)
begin
  nothing(true)
rescue TypeError => e
  p e.message
end
