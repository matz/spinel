# coding: utf-8
# frozen_string_literal: true


require_relative "nokogiri/extension"

# Nokogiri parses and searches XML/HTML very quickly, and also has
# correctly implemented CSS3 selector support as well as XPath 1.0
# support.
#
# Parsing a document returns either a Nokogiri::XML::Document, or a
# Nokogiri::HTML4::Document depending on the kind of document you parse.
#
# Here is an example:
#
#     require 'nokogiri'
#     require 'open-uri'
#
#     # Get a Nokogiri::HTML4::Document for the page we’re interested in...
#
#     doc = Nokogiri::HTML4(URI.open('http://www.google.com/search?q=tenderlove'))
#
#     # Do funky things with it using Nokogiri::XML::Node methods...
#
#     ####
#     # Search for nodes by css
#     doc.css('h3.r a.l').each do |link|
#       puts link.content
#     end
#
# See also:
#
# - Nokogiri::XML::Searchable#css for more information about CSS searching
# - Nokogiri::XML::Searchable#xpath for more information about XPath searching
module Nokogiri
  class << self
    ###
    # Parse an HTML or XML document.  +string+ contains the document.
    def parse(string, url = nil, encoding = nil, options = nil)
      if string.respond_to?(:read) ||
          /^\s*<(?:!DOCTYPE\s+)?html[\s>]/i.match?(string[0, 512])
        # Expect an HTML indicator to appear within the first 512
        # characters of a document. (<?xml ?> + <?xml-stylesheet ?>
        # shouldn't be that long)
        Nokogiri.HTML4(
          string,
          url,
          encoding,
          options || XML::ParseOptions::DEFAULT_HTML,
        )
      else
        Nokogiri.XML(
          string,
          url,
          encoding,
          options || XML::ParseOptions::DEFAULT_XML,
        )
      end.tap do |doc|
        yield doc if block_given?
      end
    end

    ###
    # Create a new Nokogiri::XML::DocumentFragment
    def make(input = nil, opts = {}, &blk)
      if input
        Nokogiri::HTML4.fragment(input).children.first
      else
        Nokogiri(&blk)
      end
    end

    ###
    # Parse a document and add the Slop decorator.  The Slop decorator
    # implements method_missing such that methods may be used instead of CSS
    # or XPath.  For example:
    #
    #   doc = Nokogiri::Slop(<<-eohtml)
    #     <html>
    #       <body>
    #         <p>first</p>
    #         <p>second</p>
    #       </body>
    #     </html>
    #   eohtml
    #   assert_equal('second', doc.html.body.p[1].text)
    #
    def Slop(*args, &block)
      Nokogiri(*args, &block).slop!
    end

    # :nodoc:
    def install_default_aliases
      warn("Nokogiri.install_default_aliases is deprecated. Please call Nokogiri::EncodingHandler.install_default_aliases instead. This will become an error in Nokogiri v1.17.0.", uplevel: 1, category: :deprecated) # deprecated in v1.14.0, remove in v1.17.0
      Nokogiri::EncodingHandler.install_default_aliases
    end
  end
end

###
# Parse a document contained in +args+.  Nokogiri will try to guess what type of document you are
# attempting to parse.  For more information, see Nokogiri.parse
#
# To specify the type of document, use {Nokogiri.XML}, {Nokogiri.HTML4}, or {Nokogiri.HTML5}.
def Nokogiri(*args, &block)
  if block
    Nokogiri::HTML4::Builder.new(&block).doc.root
  else
    Nokogiri.parse(*args)
  end
end

# spinel: the core, and what a program asks for by name. require "nokogiri"
# loads parsing (XML and HTML4), the tree (Node, NodeSet, Document,
# DocumentFragment), XPath and CSS, and serialization; every part a program
# leaves unused still costs it compile time, so the rest is loaded on request:
#   require "nokogiri/xml/builder"   XML::Builder (and Nokogiri { ... })
#   require "nokogiri/html4/builder" HTML4::Builder
#   require "nokogiri/xml/sax"       XML::SAX
#   require "nokogiri/html4/sax"     HTML4::SAX, HTML4 parsing of an IO
#   require "nokogiri/xml/reader"    XML::Reader
#   require "nokogiri/xml/schema"    XML::Schema
#   require "nokogiri/xml/relax_ng"  XML::RelaxNG
#   require "nokogiri/xslt"          XSLT
#   require "nokogiri/html5"         HTML5 (gumbo)
#   require "nokogiri/decorators/slop" Nokogiri::Slop and Document#slop!
#   require "nokogiri/encoding_handler" EncodingHandler
#   require "nokogiri/version"       VersionInfo and VERSION_INFO
#   require "nokogiri/xml/xpath_handlers"  custom XPath functions (a handler
#                                    passed to xpath or css); the gem has no such
#                                    file: `... if RUBY_ENGINE == "spinel"`
require_relative "nokogiri/version/constant"
require_relative "nokogiri/version/core"
require_relative "nokogiri/class_resolver"
require_relative "nokogiri/syntax_error"
require_relative "nokogiri/xml"
require_relative "nokogiri/html4"
require_relative "nokogiri/html"
require_relative "nokogiri/css"
