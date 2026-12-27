# A file a require of a computed name may load has no place of its own in the
# load order. Its superclass is still found through an include the file it
# requires runs: Doc::Parser is read off the class Doc, which includes ::Doc.
require_relative "computed_require_candidate_superclass/document"
require_relative "computed_require_candidate_superclass/parser/gfm"
p Doc::Parser::GFM.superclass, Doc::Parser::GFM::STOPS
p Doc::Document.new("GFM").stop, Doc::Document.new("Doc").stop
p Doc::Parser::Other.new.stop
