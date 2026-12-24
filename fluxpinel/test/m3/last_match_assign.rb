# $~ = m and its forms set the last match of the scope.
m = /(b)(c)?/.match("xby")
"a" =~ /(a)/
$~ = m
p $1, $2, $~, $`, $', $&, $+
def a(m)
  "a" =~ /(a)/
  $~ = m
  p $1, $~
  $~ = nil
  p $1, $~, Regexp.last_match
  $~ ||= m
  p $1, Regexp.last_match(1)
  $~ &&= nil
  p $~
  $~, x = m, 5
  p $&, x
end
a(m)
p $1
begin; $~ = 5; rescue TypeError => e; p e.message; end
begin; $~ = "str"; rescue TypeError => e; p e.message; end
p $~

# through the binding of a block, as SafeBuffer#gsub of Active Support does
class Buf < String
  def gsub(*args, &block)
    to_str.gsub(*args) do |*params|
      set_refs(block, $~)
      block.call(*params)
    end
  end

  def set_refs(block, match) = block.binding.eval("proc { |m| $~ = m }").call(match)
end
def wrap(s) = Buf.new(s).gsub(/&(\d);/) { |x| "<#{$1} #{$~.begin(0)} #{x}>" }
puts wrap("a &1; é &2;")
puts Buf.new("a &1;").gsub(/&(\d);/) { "<#{$1}>" }
p $1
[1].each { $~ = m }
p $1
pr = proc { |x| $~ = x }
def other(pr, m)
  "q" =~ /(q)/
  pr.call(m)
  $1
end
p other(pr, /(z)/.match("z")), $1
"mm".gsub(/(m)/) { $~ = m; $1 }.then { |s| p s, $1 }
alias $last_m $~
$last_m = m
p $last_m, $1

# the block can match or assign: gsub leaves its own last match, sub what the block left
"m1n2".gsub(/([a-z])\d/) { "q" =~ /(q)/; "" }
p $1, $~
"m1n2".sub(/([a-z])\d/) { $~ = nil; "" }
p $1, $~
"m1n2".sub(/([a-z])\d/) { "q" =~ /(q)/; "" }
p $1
"m1n2".gsub(/([A-Z])/) { "" }
p $~
"m1n2".gsub(/([a-z])/, "m" => "x")
p $1
