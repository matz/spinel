# A user object reaching a String / Integer argument slot converts through
# CRuby's implicit conversion protocol (#to_str / #to_int). This class defines
# neither, and its class is STATIC at the call, so the call can only ever
# raise: CRuby's TypeError where it runs, naming the class, never the object
# pointer in the C slot (before the protocol existed, that stopped the
# generated-C build with a message about sp_str_index_opt). The same class
# reached through a poly slot is pinned by test/implicit_conversion_args.rb.
# spinel: rbs-seed-check
class Inert
end

begin
  p "abcd".index(Inert.new)
rescue TypeError => e
  p e.message
end
