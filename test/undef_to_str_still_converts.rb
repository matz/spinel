class Foo
  def to_str = "str"
end
class Foo
  undef to_str
end
o = Foo.new
p ("a" + o rescue $!.class)
o = [Foo.new, nil][0]
p ("a" + o rescue $!.class)
p (File.basename(o) rescue $!.class)
