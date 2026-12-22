# a super to a method that CRuby has and Fluxpinel does not stops: it does not reach method_missing
require "pp"
require "date"
require "stringio"
module Hook; def method_missing(n, *a) = [:hook, n]; end
def t(o, n)
  o.__send__(n)
  puts "#{n}: ran the hook"
rescue NoMethodError => e
  puts "#{n}: #{e.message[/\Asuper/] || e.message}"
end
class Missing < KeyError; include Hook; def original_message = super; def corrections = super; end
t(Missing.new("no key"), :original_message)
t(Missing.new("no key"), :corrections)
class Shown; include Hook; def pretty_print_cycle = super; def pretty_print_instance_variables = super; end
t(Shown.new, :pretty_print_cycle)
t(Shown.new, :pretty_print_instance_variables)
class Day < Date; include Hook; def minute = super; end
t(Day.new(2020, 1, 2), :minute)
class Text < StringIO; include Hook; def nosuch_zzz = super; end
t(Text.new, :nosuch_zzz)
# a name that no class of CRuby has still reaches the hook
class Own < KeyError; include Hook; def nosuch_zzz = super; end
p Own.new("k").__send__(:nosuch_zzz)
