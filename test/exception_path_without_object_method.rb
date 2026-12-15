# Exception#path where the program defines no Object#path: LoadError and
# SyntaxError answer it, a user exception class answers its own, and any
# other exception raises NoMethodError, as in CRuby.

class PathError < StandardError
  def path
    "own_path"
  end
end

p LoadError.new("y").path
p SyntaxError.new("z").path
p PathError.new.path

begin
  require "no_such_feature_for_path_test"
rescue LoadError => le
  p le.path
end

boxed = [LoadError.new("c"), PathError.new, 1]
p boxed[0].path
p boxed[1].path

[RuntimeError.new("r"), ArgumentError.new("a")].each do |e|
  begin
    e.path
  rescue NoMethodError => ne
    p [ne.class, ne.name]
  end
end
