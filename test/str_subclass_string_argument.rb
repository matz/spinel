# an instance of a String subclass is a String where a builtin takes one:
# its bytes are read, and no to_s, to_str or to_path of it is called
class Buf < String
  def to_s = "OVERRIDE_S"
  def to_str = "OVERRIDE_STR"
  def to_path = "OVERRIDE_PATH"
end
class Sub < Buf; end
class Conv
  def to_str = "conv"
end

p File.basename(Buf.new("/a/b.rb")), File.join(Buf.new("a"), Sub.new("b")), File.extname(Buf.new("a.rb").freeze)
p File.exist?(Buf.new("/")), File.directory?(Buf.new("/")), Dir.exist?(Buf.new("/")), File.expand_path(Buf.new("/a/../b"))
p File.split(Buf.new("a/b")), File.fnmatch(Buf.new("a*"), Buf.new("ab")), File.basename(Conv.new)
File.write(Buf.new("str_subclass_arg.tmp"), Buf.new("data"))
p File.read(Buf.new("str_subclass_arg.tmp")), IO.readlines(Sub.new("str_subclass_arg.tmp"))
File.delete(Buf.new("str_subclass_arg.tmp"))

begin; raise Buf.new("boom"); rescue => e; p e.class, e.message; end
begin; raise Sub.new("frozen boom").freeze; rescue => e; p e.class, e.message; end
begin; raise ArgumentError, Buf.new("boom2"); rescue => e; p e.class, e.message; end

p "a" + Buf.new("b"), "a" + Sub.new("c").freeze
p "abc".sub(Buf.new("b"), Buf.new("X")), [Buf.new("a"), "b"].join(Buf.new("-"))
p "abc".start_with?(Buf.new("a")), "abc".include?(Buf.new("b")), "a,b".split(Buf.new(",")), "ab".index(Buf.new("b"))
p Integer(Buf.new("42")), Float(Buf.new("1.5")), Buf.new("7").to_i, ENV[Buf.new("SPINEL_NO_SUCH_VAR")]
p(/a/ =~ Buf.new("ba"), Buf.new("ba").match?(/a/), "ba" =~ Regexp.new(Buf.new("a")))
h = {"a" => 1}
g = {Buf.new("b") => 2}
p h[Buf.new("a")], g["b"], Buf.new("a") == "a", "a" == Buf.new("a")
p format(Buf.new("%d"), 3), format("%s|", Buf.new("f")), Buf.new("abc").to_sym, Buf.new("a") <=> "b"
$stdout.write(Buf.new("w\n"))
$stdout.puts(Buf.new("p"))
STDOUT << Buf.new("q\n")
print Buf.new("r\n"), Sub.new("s\n")

x = [Buf.new("a"), 1][0]
p File.basename(x), "a" + x, "abc".index(x)
def t(s) = "z" + s
p t(Buf.new("a")), t("b")
begin; File.join(nil, Buf.new("a")); rescue TypeError => e; p e.message; end
p "x#{Buf.new('in')}y", "#{Sub.new('z')}"
