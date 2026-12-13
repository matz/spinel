# $~ = v clears or replaces the last match, and is local to a method frame
"abc" =~ /b/
$~ = nil
p $~, $`, $&, Regexp.last_match
p $1, $', $+, Regexp.last_match(1)

/abc/ =~ "xxabcyy"
$~ = nil
p [$~.to_s, $~&.to_s]

"2024-05-06" =~ /(\d+)-(\d+)-(\d+)/
p $~[0], $1, $2, $3, $`, $', $+
saved = $~
"zzz" =~ /z/
p $&
$~ = saved
p $~[0], $1, $2, $3, $+, $`, $', Regexp.last_match(2)
$~ = nil
p $1, Regexp.last_match(2)
$~ = saved
p $&, $1

begin
  $~ = 3
rescue TypeError => e
  puts e.message
end
begin
  $~ = "str"
rescue TypeError => e
  puts e.message
end
p $~[0]

def clear_in_method
  $~ = nil
  [$~, $&]
end
def match_in_method
  "inner" =~ /nn/
  $~ = nil
  $~
end
"outer" =~ /ut/
p clear_in_method
p $&
p match_in_method
p $&, $`
m = "hello world".match(/o w/)
$~ = m
p $`, $&, $'
md = /(?<word>h\w+)/.match("say hello")
$~ = nil
$~ = md
p $~[:word], $1
$~ = nil
begin
  $~.pre_match
rescue NoMethodError => e
  puts e.message
end
begin
  $~.post_match
rescue NoMethodError => e
  puts e.message
end
p $~.to_s, $~&.to_s
"ab" =~ /b/
p $~.pre_match, $~.post_match, $~.to_s
