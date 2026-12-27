require_relative "doc"
module Doc
  module Parser
    class GFM < Doc::Parser::Doc
      STOPS = Regexp.union(STOP, /gfm/)
    end
  end
end
