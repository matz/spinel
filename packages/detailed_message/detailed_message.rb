# A program's own Exception#detailed_message, loaded by the parser for a
# program that defines one (sp_names_detailed_message). Exception#full_message
# and the report of an uncaught exception show what that method answers, and
# the runtime writes both: it calls the block installed here with the
# exception, whether to highlight, and the keywords full_message was given
# (nil for none).
module Spinel__DetailedMessage
  # lib/sp_poly_cold.c
  native_func :__install, [:any], :void, "sp_exc_detailed_install"
end

# (a private method answers too, as CRuby's own call ignores visibility)
def __sp_detailed_message(e, highlight, opts)
  return e.__send__(:detailed_message, highlight: highlight) if opts.nil?
  e.__send__(:detailed_message, **opts, highlight: highlight)
end

Spinel__DetailedMessage.__install(->(e, highlight, opts) { __sp_detailed_message(e, highlight, opts) })
