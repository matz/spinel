# a super to a method that CRuby has and Fluxpinel does not stops: it does not reach method_missing
require "stringio"
require "strscan"
module Hook; def method_missing(n, *a) = [:hook, n]; end
def t(o, n)
  o.__send__(n)
  puts "#{n}: ran the hook"
rescue NoMethodError => e
  puts "#{n}: #{e.message[/\Asuper/] || e.message}"
end
class Missing < KeyError; include Hook; def corrections = super; end
t(Missing.new("no key"), :corrections)
class Scan < StringScanner; include Hook; def integer_at = super; end
t(Scan.new("12"), :integer_at)
class Text < StringIO; include Hook; def nosuch_zzz = super; end
t(Text.new, :nosuch_zzz)
# a name that no class of CRuby has still reaches the hook
class Own < KeyError; include Hook; def nosuch_zzz = super; end
p Own.new("k").__send__(:nosuch_zzz)
