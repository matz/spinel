# A def a reopened builtin class gives `greet` has no parameters, so its
# scope's leading-parameter slot does not exist. Binding it through
# `String.instance_method(:greet).bind(v)` for an unproven v read that slot
# for the self's type anyway and crashed the compiler.
class String
  def greet = "hello"
end

# a receiver whose class the bind cannot prove, String side
v = ["ab", 3].first
p String.instance_method(:greet).bind(v).call

# a proven String
p String.instance_method(:greet).bind("xy").call

# an unproven non-String fails the owner test at bind, as CRuby's TypeError
w = [3, "ab"].first
begin
  String.instance_method(:greet).bind(w)
  p :no_error
rescue TypeError => e
  p e.class
end

# a subclass instance is an instance of String too
class S < String; end
p String.instance_method(:greet).bind(S.new("z")).call
