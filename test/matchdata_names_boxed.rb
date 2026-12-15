# MatchData#names and #named_captures on a match whose Regexp is not a
# literal at the call (a boxed MatchData) answer its group names and
# captures, beside a Regexp's and an Encoding's own, where they raised
# NoMethodError; nil still raises it.
res = [/(?<x>b)(?<y>c)?/, /a/]
res.each do |r|
  md = r.match("ab")
  p md.names, md.named_captures, md.named_captures(symbolize_names: true)
end
[/(?<k>z)/.match("z"), /(?<q>.)/, Encoding::UTF_8, nil].each do |v|
  p((v.names rescue $!.class))
  p((v.named_captures rescue $!.class))
end
