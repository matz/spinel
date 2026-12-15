# Exception#path on a program that also defines Object#path: LoadError and
# SyntaxError answer their own path, every other exception reaches the
# Object method, as CRuby's lookup does.

class Object
  def path
    +"obj_path"
  end
end

class PathError < StandardError
  def path
    "own_path"
  end
end

# (builtin exceptions only: the parameter is an exception)
def path_of(e)
  e.path
end

p path_of(RuntimeError.new("x"))
p path_of(ArgumentError.new)
p path_of(LoadError.new("y"))
p path_of(SyntaxError.new("z"))
p PathError.new.path

begin
  require "no_such_feature_for_path_test"
rescue LoadError => le
  p le.path
end

# a boxed exception
boxed = [RuntimeError.new("b"), PathError.new, 1]
p boxed[0].path
p boxed[1].path

# the Object method's answer is a String the caller may change
r = path_of(KeyError.new("k"))
r << "!"
p r

begin
  raise IOError, "io"
rescue => e
  p e.path
end
