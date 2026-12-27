# spinel: not-cruby -- CRuby mixes the module in; here the send is refused where it runs, its arguments evaluated
# first as ahead of any call.
module Extra; end
def noted(x)
  puts "noted"
  x
end
words = [:include, :other]
i = ARGV.size
n = words[i]
begin
  Integer.send(n, noted(Extra))
rescue NotImplementedError
  puts "refused"
end
