# erb/escape.rb -- written for Fluxpinel: ERB::Escape.html_escape in
# Ruby. CRuby's is a C extension (erb/escape.so); the table is that of
# CGI.escapeHTML.

class ERB
  module Escape
    HTML_ESCAPE = { "&" => "&amp;", "<" => "&lt;", ">" => "&gt;", "\"" => "&quot;", "'" => "&#39;" }.freeze

    def html_escape(s)
      s = s.to_s
      # byte-wise, so a String with malformed bytes is escaped too
      b = s.b
      b.match?(/[&<>"']/n) ? b.gsub(/[&<>"']/n, HTML_ESCAPE).force_encoding(s.encoding) : s
    end
    module_function :html_escape
  end
end
