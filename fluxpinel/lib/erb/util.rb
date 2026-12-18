# frozen_string_literal: true

# From CRuby 4.0 (erb 6.0.7), under the Ruby license or BSD-2-Clause.
# Changed: the documentation comments are taken out, and url_encode is
# written in Ruby for Fluxpinel: CGI.escapeURIComponent of
# CRuby leaves the characters A-Z a-z 0-9 _ - . ~ and writes the rest
# as %XX of each byte.
require 'erb/escape'

module ERB::Util
  include ERB::Escape # html_escape

  # module_function of a method that comes from an included module is
  # a NoMethodError in Fluxpinel, so the method is written here.
  def html_escape(s)
    ERB::Escape.html_escape(s)
  end
  module_function :html_escape
  alias h html_escape
  module_function :h

  def url_encode(s)
    s.to_s.b.gsub(/[^a-zA-Z0-9_\-.~]/n) do |m|
      sprintf("%%%02X", m.unpack1("C"))
    end
  end
  alias u url_encode
  module_function :u
  module_function :url_encode
end
