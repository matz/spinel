# A nil String subclass matcher matches a nil Regexp or `$!` subject. A
# non-nil one does not match them.
class SS < String; def ==(o) = true; end
s = ARGV.empty? ? nil : SS.new("q")
r = ARGV.empty? ? nil : /a/
p(case r when s then 1 else 0 end)
p(case $! when s then 1 else 0 end)
t = SS.new("q")
p(case $! when t then 1 else 0 end)
p(case /q/ when t then 1 else 0 end)
