# a method_missing that a module brings, or that calls super, keeps the raise
# of a missing name for its own class alone, and the arguments run once, in
# order
class StandardError
  def method_missing(name, *args) = [:class_hook, name, *args]
end
module Hook
  def method_missing(name, *args) = :module_hook
end
class OtherError < IOError
  include Hook
end
class Below < KeyError
  def method_missing(name, *args) = [:below, name]
end
p StandardError.new.zork
def f
  yield
rescue => e
  e
end
p f { raise "x" }.zork(1), f { raise Below, "x" }.zork

def note(n)
  print n, " "
  n
end
e = f { raise "x" }
p e.zork(note(1), *[note(2)], k: note(3))
# (each level of nesting adds one: the arguments are not copied to both arms)
p e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(e.zork(note(4))))))))))))))))).flatten.size
p e.zork((e = f { raise Below, "y" }).message), e.zork
